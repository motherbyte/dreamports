// Puts the launcher on the site (#3090): the native launcher's own C (launcher/), built to WebAssembly, with the page as
// its window (launcher/web/). After `astro build` it's at /launcher/: launcher.wasm, disk.json, which is what it finds on
// its disk, and the scripts that run it. Every page of the menu loads /launcher/start.js (src/components/Launcher.astro).
// `npm run dev` serves the same from here, built when a page first asks.
import { copyFile, mkdir, readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const SCRIPTS = ['open.js', 'start.js', 'launcher.js', 'files.js', 'games.js', 'page.js', 'sound.js', 'store.js'];
const FROM = fileURLToPath(new URL('../../launcher/web/', import.meta.url));

async function disk() {
  const { ARGS, webDisk } = await import('../../launcher/web/disk.mjs');
  return JSON.stringify({ args: ARGS, ...(await webDisk()) });
}

/** @returns {import('astro').AstroIntegration} */
export default function launcher() {
  return {
    name: 'dreamports-launcher',
    hooks: {
      'astro:server:setup': ({ server }) => {
        let program = null;
        server.middlewares.use('/launcher/', async (request, response, next) => {
          const name = (request.url ?? '').split('?')[0].slice(1);
          try {
            if (name === 'launcher.wasm') {
              const { buildWebLauncher } = await import('../../launcher/web/build.mjs');
              program ??= buildWebLauncher();
              response.setHeader('Content-Type', 'application/wasm');
              response.end(await readFile(await program));
            } else if (name === 'disk.json') {
              response.setHeader('Content-Type', 'application/json');
              response.end(await disk());
            } else if (SCRIPTS.includes(name)) {
              response.setHeader('Content-Type', 'text/javascript');
              response.end(await readFile(join(FROM, name)));
            } else next();
          } catch (error) {
            program = null;
            next(error);
          }
        });
      },
      'astro:build:done': async ({ dir, logger }) => {
        const to = join(fileURLToPath(dir), 'launcher');
        await mkdir(to, { recursive: true });
        const { buildWebLauncher } = await import('../../launcher/web/build.mjs');
        await buildWebLauncher(join(to, 'launcher.wasm'));
        await writeFile(join(to, 'disk.json'), await disk());
        await Promise.all(SCRIPTS.map((name) => copyFile(join(FROM, name), join(to, name))));
        logger.info('Built the launcher to /launcher/');
      },
    },
  };
}
