// Builds the native Dreamports SDL3 launcher binary or installed game shared libraries.
import { readdirSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { buildGameModule, buildLauncher } from '../tools/lib/c.mjs';
import { LOCAL, REPO } from '../tools/lib/paths.mjs';

const GAMES_DIR = join(REPO, 'games');

/**
 * How the launcher's games are built, whatever their console: each from its own module turned into C. A game built so
 * stops alone at a read outside its memory or a part with no code yet, says why and can go back (#2676), where one built
 * straight from its C would crash, which ends its process and, on Android, the launcher's (#2930).
 */
export const MODULE_WAY = 'module';

function moduleExt() {
  if (process.platform === 'win32') return '.dll';
  if (process.platform === 'darwin') return '.dylib';
  return '.so';
}

export function gameFolderFor(game) {
  const root = join(GAMES_DIR, game);
  for (const cand of [join(root, 'c'), root]) {
    const src = join(cand, 'src');
    if (existsSync(src) && readdirSync(src).some(name => name.endsWith('.c'))) {
      return cand;
    }
  }
  return null;
}

function isCliEntry() {
  return Boolean(process.argv[1]) && import.meta.url === pathToFileURL(process.argv[1]).href;
}

if (isCliEntry()) {
  const args = process.argv.slice(2);
  if (args[0] === '--module') {
    const game = args[1];
    if (!game) {
      console.error('Usage: node launcher/build.mjs --module <game> [--out <path>]');
      process.exit(2);
    }
    const folder = gameFolderFor(game);
    if (!folder) {
      console.error(`No C sources found for game "${game}".`);
      process.exit(2);
    }
    const outIdx = args.indexOf('--out');
    const outDir = join(LOCAL, 'launcher', 'modules');
    const out = outIdx >= 0 && args[outIdx + 1] ? args[outIdx + 1] : join(outDir, `${game}${moduleExt()}`);
    console.log(await buildGameModule(folder, out, { way: MODULE_WAY }));
  } else if (args[0] === '--all-modules') {
    const outDir = args[1] || join(LOCAL, 'launcher', 'modules');
    const entries = readdirSync(GAMES_DIR, { withFileTypes: true }).filter(e => e.isDirectory() && gameFolderFor(e.name));
    for (const e of entries.sort((a, b) => a.name.localeCompare(b.name))) {
      const folder = gameFolderFor(e.name);
      const out = join(outDir, `${e.name}${moduleExt()}`);
      console.log(await buildGameModule(folder, out, { way: MODULE_WAY }));
    }
  } else {
    const defaultOut = join(LOCAL, 'launcher', process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher');
    const out = args[0] || defaultOut;
    console.log(buildLauncher(out));
  }
}
