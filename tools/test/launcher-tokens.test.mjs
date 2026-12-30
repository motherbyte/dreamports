// Holds src/styles/tokens.css to launcher/tokens.h and proves C11 header portability across pixel formats.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { after, test } from 'node:test';
import { COMPUTER_FLAGS, LAUNCHER_DIR } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { TOKENS_CSS_PATH, TOKENS_H_PATH, generateTokensCss, parseTokens } from '../../launcher/tools/gen-tokens.mjs';

const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
const dir = join(LOCAL, 'tmp', `launcher-tokens-${process.pid}`);

after(() => rmSync(dir, { recursive: true, force: true }));

test('src/styles/tokens.css matches launcher/tokens.h byte-for-byte', () => {
  const header = readFileSync(TOKENS_H_PATH, 'utf8');
  const expected = generateTokensCss(header);
  const actual = readFileSync(TOKENS_CSS_PATH, 'utf8');
  assert.equal(actual, expected, 'Run: node launcher/tools/gen-tokens.mjs --write');
});

test('launcher/tokens.h compiles under strict ISO C11, packs multi-platform pixels, and matches theme & transitions', () => {
  const tokens = parseTokens(readFileSync(TOKENS_H_PATH, 'utf8'));
  assert.ok(tokens.LIGHT_PAGE_R === 255 && tokens.DARK_PAGE_B === 36, 'parsed RGB tokens cleanly');
  assert.equal(tokens.MS_ROW_GLIDE, 420);
  assert.equal(tokens.MS_COVER_BACK_WAIT, 6000);

  mkdirSync(dir, { recursive: true });
  const cPath = join(dir, 'test_tokens.c');
  const exePath = join(dir, process.platform === 'win32' ? 'test_tokens.exe' : 'test_tokens');

  const cSource = `
#include "tokens.h"
#include "theme.h"
#include "mark.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\\n", (msg)); return 1; } } while (0)

int main(void) {
  /* 32-bit little-endian RGBA8888 (Linux/Android/Vita/PSP 8888) */
  CHECK(DP_TOK_RGBA(DP_TOK_LIGHT_BLUE) == 0xFFB04F1Au, "LIGHT_BLUE RGBA8888");
  CHECK(DP_TOK_RGBA(DP_TOK_DARK_PAGE) == 0xFF240A05u, "DARK_PAGE RGBA8888");

  /* 32-bit BGRA8888 (Windows GDI/D3D, macOS) */
  CHECK(DP_TOK_BGRA(DP_TOK_LIGHT_BLUE) == 0xFF1A4FB0u, "LIGHT_BLUE BGRA8888");

  /* 16-bit RGB565 (PSP 5650 / embedded LCD) */
  CHECK(DP_TOK_RGB565_OF(DP_TOK_LIGHT_PAGE) == 0xFFFFu, "LIGHT_PAGE RGB565");
  CHECK(DP_TOK_RGB565(255u, 0u, 0u) == 0xF800u, "Pure red RGB565");
  CHECK(DP_TOK_RGB565(0u, 255u, 0u) == 0x07E0u, "Pure green RGB565");
  CHECK(DP_TOK_RGB565(0u, 0u, 255u) == 0x001Fu, "Pure blue RGB565");

  /* 15-bit BGR555 (Nintendo DS & Game Boy Advance hardware framebuffer) */
  CHECK(DP_TOK_BGR555_OF(DP_TOK_LIGHT_PAGE) == 0x7FFFu, "LIGHT_PAGE BGR555");
  CHECK(DP_TOK_BGR555(255u, 0u, 0u) == 0x001Fu, "Pure red BGR555");
  CHECK(DP_TOK_BGR555(0u, 255u, 0u) == 0x03E0u, "Pure green BGR555");
  CHECK(DP_TOK_BGR555(0u, 0u, 255u) == 0x7C00u, "Pure blue BGR555");

  /* 16-bit RGB5551 (PSP 5551 / PS1 / N64) */
  CHECK(DP_TOK_RGB5551(255u, 255u, 255u, 255u) == 0xFFFFu, "White opaque RGB5551");
  CHECK(DP_TOK_RGB5551(255u, 255u, 255u, 0u) == 0x7FFFu, "White transparent RGB5551");

  /* Runtime C theme and transition tables match tokens.h */
  const dp_theme_palette *pl = dp_theme_palette_for(DP_THEME_MODE_LIGHT);
  const dp_theme_palette *pd = dp_theme_palette_for(DP_THEME_MODE_DARK);
  CHECK(pl->page == DP_TOK_RGBA(DP_TOK_LIGHT_PAGE), "runtime light page");
  CHECK(pl->blue == DP_TOK_RGBA(DP_TOK_LIGHT_BLUE), "runtime light blue");
  CHECK(pl->dim == DP_TOK_RGBA(DP_TOK_LIGHT_DIM_SOLID), "runtime light dim solid");
  CHECK(pd->page == DP_TOK_RGBA(DP_TOK_DARK_PAGE), "runtime dark page");
  CHECK(pd->act == DP_TOK_RGBA(DP_TOK_DARK_ACT), "runtime dark act");
  CHECK(dp_transition_ms(DP_TRANSITION_PIXELS, DP_FX_COVER) == DP_TOK_MS_FX_PIXELS, "pixels duration");
  CHECK(dp_transition_ms(DP_TRANSITION_POWER, DP_FX_REVEAL) == DP_TOK_MS_FX_POWER_REVEAL, "power reveal duration");
  CHECK(dp_transition_ms(DP_TRANSITION_DIVE, DP_FX_COVER) == (DP_TOK_MS_FX_DIVE_LIFT + DP_TOK_MS_FX_DIVE_GLIDE), "dive cover duration");

  return 0;
}
`;
  writeFileSync(cPath, cSource, 'utf8');

  /* Verify tokens.h compiles standalone under strict ISO C11 -pedantic with zero OS headers */
  const pedanticObj = join(dir, 'tokens_only.o');
  const pedanticC = join(dir, 'tokens_only.c');
  writeFileSync(pedanticC, '#include "tokens.h"\nuint32_t dp_tok_probe(void) { return DP_TOK_RGBA(DP_TOK_LIGHT_BLUE); }\n', 'utf8');
  const pedComp = spawnSync(cc, [
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic', '-c',
    '-I', LAUNCHER_DIR, '-o', pedanticObj, pedanticC,
  ], { cwd: REPO, encoding: 'utf8', maxBuffer: 1 << 24 });
  assert.equal(pedComp.status, 0, `${cc} -pedantic failed:\n${pedComp.stderr}`);
  assert.equal((pedComp.stderr || '').trim(), '', `unexpected -pedantic warnings:\n${pedComp.stderr}`);

  const comp = spawnSync(cc, [
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
    ...COMPUTER_FLAGS,
    '-I', LAUNCHER_DIR,
    '-o', exePath,
    cPath,
    join(LAUNCHER_DIR, 'theme.c'),
    join(LAUNCHER_DIR, 'mark.c'),
    join(LAUNCHER_DIR, 'canvas.c'),
    join(LAUNCHER_DIR, 'media.c'),
    ...(process.platform === 'win32' ? [] : ['-lm']),
  ], { cwd: REPO, encoding: 'utf8', maxBuffer: 1 << 24 });
  assert.equal(comp.status, 0, `${cc} failed:\n${comp.stderr}`);
  assert.equal((comp.stderr || '').trim(), '', `unexpected compiler warnings:\n${comp.stderr}`);

  const run = spawnSync(exePath, [], { cwd: REPO, encoding: 'utf8' });
  assert.equal(run.status, 0, `test_tokens failed:\n${run.stderr}`);
});
