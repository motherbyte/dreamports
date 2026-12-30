// Worker thread for parallel per-file @yowasp/clang object compilation (used by tools/lib/c.mjs on multi-file cache misses).
import { parentPort } from 'node:worker_threads';
import { loadClang } from './clang.mjs';

const { runClang } = await loadClang();

parentPort.on('message', async ({ index, ask, tree }) => {
  let unitSaid = '';
  const unitStderr = bytes => { if (bytes) unitSaid += Buffer.from(bytes).toString('utf8'); };
  try {
    const object = await runClang(ask, tree, { stdout: unitStderr, stderr: unitStderr });
    if (object?.['object.o']) {
      parentPort.postMessage({ index, made: Buffer.from(object['object.o']), said: unitSaid.trim() });
    } else {
      parentPort.postMessage({ index, error: unitSaid.trim() || 'the compiler wrote nothing.' });
    }
  } catch (error) {
    parentPort.postMessage({ index, error: unitSaid.trim() || String(error.message ?? error).trim() });
  }
});
parentPort.postMessage({ ready: true });
