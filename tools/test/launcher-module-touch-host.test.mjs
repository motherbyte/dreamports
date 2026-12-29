// Launcher touch controls, host reconfigure pacing, touch panel scrolling, and window state tests.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, launcherNetLibs, sdl3Flags } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { cc, ext, launcherIn, runCompile } from './launcher-shared.mjs';

test('touch controls, button opacity, headless portrait overlay, and android sign targets work cleanly', () => {
  const work = join(LOCAL, 'tmp', `launcher-touch-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const testBin = join(work, process.platform === 'win32' ? 'test_touch.exe' : 'test_touch');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const dlLibs = process.platform === 'linux' ? ['-ldl'] : [];
    const netLibs = launcherNetLibs();
    const libs = [...dlLibs, ...netLibs, '-lm', ...(process.platform === 'win32' ? ['-lbcrypt'] : [])];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', testBin,
      join(LAUNCHER_DIR, 'test_touch.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'net.c'),
      ...libs,
    ]);
    const unitRes = spawnSync(testBin, [], { encoding: 'utf8' });
    assert.equal(unitRes.status, 0, unitRes.stderr || unitRes.stdout);
    assert.ok(unitRes.stdout.includes('touch tests passed'), unitRes.stdout);

    // Sign tool accepts android-arm64 and android-x64 targets cleanly
    const signTool = join(LAUNCHER_DIR, 'sign.mjs');
    const keyDir = join(work, 'android-keys');
    const keyRes = spawnSync(process.execPath, [signTool, '--keygen', keyDir], { encoding: 'utf8' });
    assert.equal(keyRes.status, 0, keyRes.stderr || keyRes.stdout);
    const privKeyPath = join(keyDir, 'dreamports-release.key');
    const dummyMod = join(work, `dummy-android${ext}`);
    writeFileSync(dummyMod, Buffer.from('ELF-android-test-module'));
    for (const target of ['android-arm64', 'android-x64']) {
      const sres = spawnSync(process.execPath, [
        signTool, '--module', dummyMod, '--target', target, '--key', privKeyPath,
      ], { encoding: 'utf8' });
      assert.equal(sres.status, 0, sres.stderr || sres.stdout);
      assert.match(readFileSync(`${dummyMod}.sig`, 'utf8'), /^[0-9a-f]{128}\r?\n$/);
    }

    if (!sdl3Flags()) return;

    const launcher = launcherIn(work);
    const envDummy = { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' };
    const shared = process.platform === 'win32'
      ? ['-shared']
      : process.platform === 'darwin'
        ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden']
        : ['-shared', '-fPIC', '-fvisibility=hidden'];
    const rom = Buffer.from([0x12, 0x34, 0x56, 0x78]);
    const sha = createHash('sha1').update(rom).digest('hex');
    const romPath = join(work, 'game.gba');
    writeFileSync(romPath, rom);

    const modSrc = join(work, 'touch_mod.c');
    const modOut = join(work, `touch_mod${ext}`);
    writeFileSync(modSrc, `
      #include "module.h"
      #include <string.h>
      static uint32_t g_fb[120 * 80];
      static dp_frame g_cur = { g_fb, 120, 80, 120 };
      static const char *BTNS[] = { "A", "B" };
      static const dp_copy_version VERS[] = {{ "usa", "${sha}", "Touch Game", "TGME", 4u }};
      static const dp_copy_slot SLOTS[] = {{ "main", "Game (.gba)", DP_COPY_CARTRIDGE, 1, ".gba", 64u, VERS, 1u }};
      static const dp_module_info INFO = {
        "touch-test", "Touch Test", "gba", "Game Boy Advance", "direct",
        120, 80, 1, 60, 44100.0, 0, 0, BTNS, 2u, SLOTS, 1u, NULL, 0u, NULL, 0u
      };
      static const dp_module_info *fn_info(void) { return &INFO; }
      static int fn_save_path(const char *p) { (void)p; return 1; }
      static void fn_save_notify(dp_save_notify_fn f, void *u) { (void)f; (void)u; }
      static void fn_unlock_notify(dp_unlock_notify_fn f, void *u) { (void)f; (void)u; }
      static uint32_t fn_saves_w(void) { return 0u; }
      static uint32_t fn_saves_f(void) { return 0u; }
      static void fn_sp(const char *w) { (void)w; }
      static int fn_attach(const char *s, const char *p) { (void)s; (void)p; return 1; }
      static int fn_attached(const char *s) { (void)s; return 1; }
      static int fn_ex_avail(const char *s) { (void)s; return 0; }
      static int fn_ex_get(const char *s) { (void)s; return 0; }
      static int fn_ex_set(const char *s, int e) { (void)s; (void)e; return 0; }
      static void fn_rate(int r, int raw) { (void)r; (void)raw; }
      static int fn_start(void) { return 1; }
      static int fn_step(const dp_input *in) {
        for (int i = 0; i < 120 * 80; i++) g_fb[i] = 0xFF203040u;
        if (in && (in->buttons & 1u)) g_fb[0] = 0xFF00FF00u;
        return 1;
      }
      static int fn_draw(dp_frame *out) { *out = g_cur; return 1; }
      static int fn_snd(float *l, float *r, int n) { memset(l, 0, (size_t)n * 4u); memset(r, 0, (size_t)n * 4u); return 1; }
      static int fn_stop(void) { return 0; }
      static const char *fn_err(void) { return NULL; }
      static void fn_clr(void) {}
      static void fn_shut(void) {}
      static const dp_module_api API = {
        DP_MODULE_ABI_VERSION, sizeof(dp_module_api), fn_info,
        fn_save_path, fn_save_notify, fn_unlock_notify, fn_saves_w, fn_saves_f,
        fn_sp, fn_attach, fn_attached, fn_ex_avail, fn_ex_get, fn_ex_set,
        fn_rate, fn_start, fn_step, fn_draw, fn_snd, fn_stop, fn_err, fn_clr, fn_shut
      };
      DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
        if (mod) *mod = DP_MODULE_ABI_VERSION;
        if (api) *api = &API;
        return host == DP_MODULE_ABI_VERSION ? 1 : 0;
      }
    `);
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', modOut, modSrc]);

    const plainDump = join(work, 'plain.bin');
    const touchDump = join(work, 'touch.bin');
    const plainRes = spawnSync(launcher, [
      modOut, romPath, '--allow-unsigned', '--headless', '--touch-controls', 'off',
      '--frames', '3', '--dump', plainDump, '--save', join(work, 't1.sav'),
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(plainRes.status, 0, plainRes.stderr || plainRes.stdout);

    const portraitRes = spawnSync(launcher, [
      modOut, romPath, '--allow-unsigned', '--headless', '--window-size', '400x800',
      '--touch-controls', 'on', '--touch-opacity', '75',
      '--frames', '3', '--dump', touchDump, '--save', join(work, 't2.sav'),
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(portraitRes.status, 0, portraitRes.stderr || portraitRes.stdout);
    // Game frame dump bytes must remain completely untouched by the window-space touch overlay
    assert.deepEqual(readFileSync(touchDump), readFileSync(plainDump));

    // Settings UI persists Button opacity to profile and Forget resets back to 60
    const profDir = join(work, 'profile');
    const setRes = spawnSync(launcher, [
      '--headless', '--profile', profDir, '--settings',
      '--ui-keys', `${'D'.repeat(11)}RRRB`,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(setRes.status, 0, setRes.stderr || setRes.stdout);
    assert.match(readFileSync(join(profDir, 'settings.tsv'), 'utf8'), /^touch_opacity\t75$/m);

    const fgtRes = spawnSync(launcher, [
      '--headless', '--profile', profDir, '--settings',
      '--ui-keys', `${'D'.repeat(13)}AB`,
    ], { encoding: 'utf8', env: envDummy });
    assert.equal(fgtRes.status, 0, fgtRes.stderr || fgtRes.stdout);
    assert.match(readFileSync(join(profDir, 'settings.tsv'), 'utf8'), /^touch_opacity\t60$/m);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('PR 1: dp_host_reconfigure suppresses held keys/mouse across transitions, captures sub-frame clicks, and paces UI without double-waiting', () => {
  const sdl = sdl3Flags();
  if (!sdl) return;
  const work = join(LOCAL, 'tmp', `launcher-host-input-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const out = join(work, process.platform === 'win32' ? 'test_host_input.exe' : 'test_host_input');
    const src = join(work, 'test_host_input.c');
    writeFileSync(src, `
      #include "host/host.h"
      #include <SDL3/SDL.h>
      #include <assert.h>
      #include <stdio.h>
      #include <string.h>

      int main(void) {
        dp_host_config cfg;
        memset(&cfg, 0, sizeof cfg);
        cfg.title = "Test Host";
        cfg.screen_width = 640;
        cfg.screen_height = 400;
        cfg.headless = 1;
        cfg.headless_win_w = 640;
        cfg.headless_win_h = 400;
        cfg.sound_rate = 48000.0;

        char err[256] = {0};
        dp_host *host = dp_host_open(&cfg, err, sizeof err);
        assert(host != NULL);

        dp_host_events ev;
        dp_host_inject_key(host, DP_KEY_ENTER, 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) != 0u);

        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) == 0u);

        /* Reconfigure while Enter stays held: next poll must NOT synthesize a phantom edge */
        cfg.screen_width = 240;
        cfg.screen_height = 160;
        assert(dp_host_reconfigure(host, &cfg, err, sizeof err) == 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) == 0u);

        /* Release and press again -> edge fires cleanly */
        dp_host_inject_key(host, DP_KEY_ENTER, 0);
        dp_host_poll(host, &ev);
        dp_host_inject_key(host, DP_KEY_ENTER, 1);
        dp_host_poll(host, &ev);
        assert((ev.ui_keys & DP_UI_ACTIVATE) != 0u);
        dp_host_inject_key(host, DP_KEY_ENTER, 0);
        dp_host_poll(host, &ev);

        /* Sub-frame quick mouse down + up in one frame is still captured accurately */
        SDL_Event dn;
        memset(&dn, 0, sizeof dn);
        dn.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        dn.button.button = SDL_BUTTON_LEFT;
        dn.button.x = 120.0f;
        dn.button.y = 80.0f;
        SDL_PushEvent(&dn);

        SDL_Event up;
        memset(&up, 0, sizeof up);
        up.type = SDL_EVENT_MOUSE_BUTTON_UP;
        up.button.button = SDL_BUTTON_LEFT;
        up.button.x = 120.0f;
        up.button.y = 80.0f;
        SDL_PushEvent(&up);

        SDL_Event wh;
        memset(&wh, 0, sizeof wh);
        wh.type = SDL_EVENT_MOUSE_WHEEL;
        wh.wheel.y = -1.0f;
        SDL_PushEvent(&wh);

        dp_host_poll(host, &ev);
        assert(ev.mouse_clicked == 1);
        assert(ev.mouse_wheel_y == -1);

        /* Queued click right before reconfigure is drained so it cannot leak into next screen */
        SDL_PushEvent(&dn);
        assert(dp_host_reconfigure(host, &cfg, err, sizeof err) == 1);
        dp_host_poll(host, &ev);
        assert(ev.mouse_clicked == 0);

        uint64_t last_ns = 0ULL;
        uint32_t dt_ms = 0u;
        dp_host_pace_ui_frame(host, &last_ns, &dt_ms);
        assert(dt_ms == 16u);

        dp_host_close(host);
        printf("host input pacing tests passed\\n");
        return 0;
      }
    `);
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      ...sdl.cflags,
      '-o', out,
      src,
      join(LAUNCHER_DIR, 'host', 'sdl3.c'),
      join(LAUNCHER_DIR, 'host', 'sdl3_gpu.c'),
      join(LAUNCHER_DIR, 'host', 'gles2.c'),
      join(LAUNCHER_DIR, 'gpu.c'),
      join(LAUNCHER_DIR, 'audio.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'theme.c'),
      join(LAUNCHER_DIR, 'touch_ui.c'),
      ...sdl.libs,
      '-lm',
    ]);
    if (process.platform === 'win32' && sdl.dllPath && existsSync(sdl.dllPath)) {
      copyFileSync(sdl.dllPath, join(work, 'SDL3.dll'));
    }
    const res = spawnSync(out, [], {
      encoding: 'utf8',
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('host input pacing tests passed'), res.stdout);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('a finger scrolls every panel of the launcher and presses nothing on the way, and a tap still presses', () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-finger-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(join(work, 'modules'), { recursive: true });
  try {
    const launcher = launcherIn(work);
    // a made-up game with more extras, achievements and facts than a phone shows at once
    const copy = join(work, 'copy.bin');
    writeFileSync(copy, Buffer.alloc(1024, 7));
    const list = (n, line) => Array.from({ length: n }, (_, i) => line(i)).join('\n');
    const source = join(work, 'finger.c'), module = join(work, 'modules', `finger${ext}`);
    writeFileSync(source, `
#include "module.h"
#include <string.h>
static const char *BUTTONS[] = { "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "L", "R" };
static const dp_copy_version VERSIONS[] = { { "Any", "${createHash('sha1').update(readFileSync(copy)).digest('hex')}", "Made up", "MADE", 1024u } };
static const dp_copy_slot COPIES[] = { { "main", "Made-up copy", DP_COPY_CARTRIDGE, 1, ".bin", 4096u, VERSIONS, 1u } };
static const dp_extra_desc EXTRAS[] = {
${list(12, i => `  { "extra-${i}", "Made-up extra ${i}", "What number ${i} adds to the game.", NULL, 0 },`)}
};
static const dp_achievement_desc TROPHIES[] = {
${list(20, i => `  { "trophy-${i}", "Made-up trophy ${i}", "For the thing number ${i}.", 0 },`)}
};
static const dp_asset_fact FACTS[] = {
${list(24, i => `  { "Made-up fact ${i}", "Its value is ${i * 7}" },`)}
};
static const dp_module_info INFO = {
  "finger", "Finger Test", "gba", "Game Boy Advance", "direct",
  240, 160, 1, 60, 48000.0, 0, 0, BUTTONS, 10u, COPIES, 1u, EXTRAS, 12u, TROPHIES, 20u
};
static uint32_t px[240 * 160];
static const dp_module_info *m_info(void) { return &INFO; }
static int m_path(const char *p) { (void)p; return 1; }
static void m_save(dp_save_notify_fn fn, void *u) { (void)fn; (void)u; }
static void m_unlock(dp_unlock_notify_fn fn, void *u) { (void)fn; (void)u; }
static uint32_t m_none(void) { return 0u; }
static void m_words(const char *w) { (void)w; }
static int m_attach(const char *id, const char *p) { (void)id; (void)p; return 1; }
static int m_yes(const char *id) { (void)id; return 1; }
static int m_no(const char *id) { (void)id; return 0; }
static int m_set(const char *id, int on) { (void)id; (void)on; return 1; }
static void m_rate(int r, int raw) { (void)r; (void)raw; }
static int m_start(void) { return 1; }
static int m_step(const dp_input *in) { (void)in; return 1; }
static int m_draw(dp_frame *out) { out->pixels = px; out->width = 240; out->height = 160; out->stride_pixels = 240; return 1; }
static int m_sound(float *l, float *r, int n) { memset(l, 0, (size_t)n * sizeof *l); memset(r, 0, (size_t)n * sizeof *r); return 1; }
static int m_stopped(void) { return 0; }
static const char *m_error(void) { return NULL; }
static void m_nothing(void) {}
static const dp_module_api API = {
  DP_MODULE_ABI_VERSION, sizeof(dp_module_api), m_info, m_path, m_save, m_unlock, m_none, m_none, m_words, m_attach,
  m_yes, m_yes, m_no, m_set, m_rate, m_start, m_step, m_draw, m_sound, m_stopped, m_error, m_nothing, m_nothing
};
DP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) {
  if (mod) *mod = DP_MODULE_ABI_VERSION;
  if (api) *api = &API;
  return host == DP_MODULE_ABI_VERSION ? 1 : 0;
}
DP_MODULE_API const dp_asset_bundle *dp_module_assets(const char *path) {
  static dp_asset_bundle bundle;
  (void)path;
  bundle.struct_size = sizeof bundle;
  bundle.facts = FACTS;
  bundle.fact_count = 24u;
  return &bundle;
}
`);
    const shared = process.platform === 'win32' ? ['-shared']
      : process.platform === 'darwin' ? ['-dynamiclib', '-fPIC', '-fvisibility=hidden'] : ['-shared', '-fPIC', '-fvisibility=hidden'];
    runCompile(['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-DDP_MODULE_BUILDING', ...shared, '-I', LAUNCHER_DIR, '-o', module, source]);

    const W = 384, PULL = 96, X = 190;
    const profile = join(work, 'profile');
    /** Runs a panel with the script's lines, giving its pictures from the last on: what is written in each row of pixels. */
    const run = (args, dump, lines, H = 480) => {
      const script = join(work, 'script.txt'), bin = join(work, 'dump.bin');
      writeFileSync(script, `${lines.join('\n')}\n`);
      const res = spawnSync(launcher, [
        ...args, '--allow-unsigned', '--headless', '--frames', '400', '--profile', profile, '--ui-size', `${W}x${H}`,
        '--ui-scale', '1', '--system-theme', 'light', '--ui-script', script, `--dump-${dump}`, bin,
      ], { encoding: 'utf8', timeout: 60000, env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
      assert.equal(res.status, 0, `${args.join(' ')}: ${res.stderr || res.stdout}`);
      const raw = readFileSync(bin), size = 8 + W * H * 4;
      rmSync(bin);
      assert.ok(raw.length > 0 && raw.length % size === 0 && raw.readUInt32LE(0) === W && raw.readUInt32LE(4) === H, `${dump}: ${raw.length} bytes`);
      return at => {
        const from = raw.length - (at + 1) * size + 8;
        return Array.from({ length: H }, (_, y) => {
          let row = '';
          for (let x = 20; x < W - 20; x++) row += raw[from + (y * W + x) * 4 + 1] < 110 ? '#' : ' ';
          return row.trimEnd();
        });
      };
    };
    /** How far what is written between the title and the bottom bar went up from one picture to the other. */
    const wentUp = (before, after, top = 110) => {
      let best = 0, most = 0;
      for (let d = -200; d <= 200; d++) {
        let same = 0;
        for (let y = top; y < after.length - 90; y++) if (after[y] && after[y] === before[y + d]) same++;
        if (same > most || (same === most && Math.abs(d) < Math.abs(best))) [most, best] = [same, d];
      }
      assert.ok(most >= 20, `only ${most} rows of one picture are in the other`);
      return best;
    };
    const settings = () => existsSync(join(profile, 'settings.tsv')) ? readFileSync(join(profile, 'settings.tsv'), 'utf8') : '';

    const game = [module, copy], catalog = ['--modules-dir', join(work, 'modules'), '--entries-dir', join(work, 'none'), '--media-dir', join(work, 'none')];
    const inGame = [...game, '--hold-key', 'h', '--touch-controls', 'on'];
    for (const [name, args, dump, { open = [], tall = 480, top, up = PULL - 8 } = {}] of [
      ['Settings', ['--settings'], 'settings'],
      ['About', ['--about'], 'about'],
      ['Profile', ['--show-profile'], 'profile'],
      ['Controls', ['--controls'], 'controls'],
      ["Get Dreamports' sources", ['--get-games', '--source', join(work, 'none')], 'downloads', { open: ['key s'], tall: 320 }],
      ["a game's page", catalog, 'catalog', { open: ['key Enter', 'key Enter', 'wait 60'] }],
      ['choosing a copy', [...game, '--setup'], 'setup'],
      ['Achievements', [...game, '--achievements'], 'achievements'],
      // its facts go by whole ones, of which this takes one with it
      ['the asset viewer', [...game, '--viewer'], 'viewer', { top: 250, up: 50 }],
      ['Settings in a game', inGame, 'pause'],
      ['Report a problem', inGame, 'report', { open: [...Array(5).fill('key ArrowDown'), 'key Enter'], tall: 320, top: 60 }],
    ]) {
      rmSync(profile, { recursive: true, force: true });
      run(args, dump, [...open, 'wait 10'], tall);
      const kept = settings();
      rmSync(profile, { recursive: true, force: true });
      const from = tall - 150;
      const picture = run(args, dump, [
        ...open, 'wait 3', `touch down ${X} ${from}`, 'wait 2',
        ...Array.from({ length: 16 }, (_, i) => `touch move ${X} ${from - (i + 1) * (PULL / 16)}`), 'wait 6',
        `touch up ${X} ${from - PULL}`, 'wait 6',
      ], tall);
      // the rows go as far as the finger, less what it takes to tell a pull from a tap
      assert.equal(wentUp(picture(2 + 1 + 16 + 6 + 1 + 6), picture(0), top), up, `${name} went up by as much as the finger`);
      assert.equal(settings(), kept, `${name}: the pull changed a setting`);
    }

    // a finger that lifts about where it landed presses the row, as it lifts; Menu sounds is the first one in Settings
    const press = ['wait 3', 'touch down 330 154', 'wait 2', 'touch move 333 156', 'wait 2'];
    rmSync(profile, { recursive: true, force: true });
    run(['--settings'], 'settings', press);
    assert.doesNotMatch(settings(), /^menu_sounds\t1$/m, 'nothing is pressed while the finger is down');
    run(['--settings'], 'settings', [...press, 'touch up 333 156', 'wait 2']);
    assert.match(settings(), /^menu_sounds\t1$/m, 'the row is pressed as it lifts');

    // one that lets go while moving sends the rows on, and one put on them then stops them there
    const flick = ['wait 3', 'touch down 190 330', ...[324, 318, 312, 306, 300].map(y => `touch move 190 ${y}`), 'touch up 190 300'];
    const glided = run(['--about'], 'about', [...flick, 'wait 150']), far = wentUp(glided(157), glided(0));
    assert.ok(far > 100 && far < 170, `the rows went ${far} up, of which the finger took them 22`);
    const stopped = run(['--about'], 'about', [...flick, 'wait 8', 'touch down 190 200', 'wait 9', 'touch up 190 200', 'wait 9']);
    const before = wentUp(stopped(20 + 7), stopped(20)), after = wentUp(stopped(19), stopped(0));
    assert.ok(before > 10, `they were still going, ${before} in 7 pictures`);
    assert.equal(after, 0, 'and went no further');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('the launcher opens where and as it was left, and a run with no window leaves that alone', () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', `launcher-window-${process.pid}`);
  const modules = join(work, 'modules');
  const profile = join(work, 'profile');
  const kept = join(profile, 'window.tsv');
  rmSync(work, { recursive: true, force: true });
  mkdirSync(modules, { recursive: true });
  try {
    const launcher = launcherIn(work);
    // the window is a shown one on SDL's own made-up screen, 1024 by 768, so nothing opens on the desktop
    const settings = (keys, ...words) => {
      const run = spawnSync(launcher, ['--allow-unsigned', '--modules-dir', modules, '--profile', profile, '--settings', '--ui-keys', keys, ...words], {
        encoding: 'utf8',
        timeout: 60_000,
        env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', SDL_RENDER_DRIVER: 'software' },
      });
      assert.equal(run.status, 0, run.stderr);
      return existsSync(kept) ? readFileSync(kept, 'utf8') : '';
    };
    const fullScreen = 'DDDDDDDDDA....'; // down to Full screen, and pressed
    assert.equal(settings('....'), '', 'a window nobody touched has nothing to keep');
    const filled = settings(fullScreen);
    assert.match(filled, /^dp-window-v1\nsize\t\d+\t\d+\nplace\t-?\d+\t-?\d+\nfull_screen\n$/);
    assert.equal(settings('....'), filled, 'the next start fills the screen too');
    const out = settings(fullScreen);
    assert.equal(out, filled.replace('full_screen\n', ''), 'and out of it the window is as large as it was, and where it was');
    assert.equal(settings(fullScreen, '--headless'), out, 'a run with no window neither knows nor keeps it');

    // left on a screen that's gone, and larger than the one there is
    writeFileSync(kept, 'dp-window-v1\nsize\t4000\t3000\nplace\t9000\t-4000\n');
    const back = settings(fullScreen);
    const [w, h, x, y] = /size\t(\d+)\t(\d+)\nplace\t(-?\d+)\t(-?\d+)/.exec(back).slice(1).map(Number);
    assert.ok(w >= 640 && h >= 400 && x >= 0 && y >= 0 && x + w <= 1024 && y + h <= 768, `it comes back into view: ${back}`);

    // and a file that says nothing sensible is as none
    writeFileSync(kept, 'dp-window-v1\nsize\t-5\tmany\nplace\t\n');
    assert.equal(settings(fullScreen), filled);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});
