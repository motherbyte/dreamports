// One of the threads that make a version's copies with the stack's calls in, several at once (openStacks in stack.mjs).
// What they're all made from comes as the thread starts, read once by the program that started it, and then one file at
// a time. The copy and its note are written here, and the program that asked reads them back.

import { parentPort, workerData } from 'node:worker_threads';
import { filesIn } from './match.mjs';
import { makeCopy } from './stack.mjs';

const { repo, out, args, filesTree, addresses, named, keeps } = workerData;
const addressOf = name => addresses.get(name) ?? null, valueOf = name => named.get(name) ?? null;
const folders = new Map();

parentPort.on('message', async ({ key, ...asked }) => {
  try {
    if (!folders.has(asked.root)) folders.set(asked.root, filesIn(asked.root));
    await makeCopy({ ...asked, repo, out, args, filesTree, addressOf, valueOf, keeps, files: folders.get(asked.root) }, key);
  } catch {
    // left for the program itself, which makes it again and says what stopped it
  }
  parentPort.postMessage(null);
});
