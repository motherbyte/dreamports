// How many recordings `prove` plays at the same time. Each one keeps a page of the browser busy and, while its
// original runs, the reference emulator, and holds memory for both. So the answer comes from what this computer has
// free as prove starts, never from a number someone set: another prove running here at the same time, as a second
// person's or agent's would, leaves less room, and each gets fewer. Nothing is shared between them, so none waits
// for another.

import { readFileSync } from 'node:fs';
import os from 'node:os';

/** The most at once. Past it the longest recording sets the time, and more pages only take memory: Sonic Advance in
 *  C's 72 recordings took 110 seconds with 8 and 91 with 12, on a computer with 28 threads. */
export const MOST = 8;
// what one recording being played takes, as measured on that game, the largest there is: a core and a half, between
// its page, its thread of the tool and its original, and 360 MB of memory, with some to spare
const CORES_EACH = 1.5, BYTES_EACH = 500e6;
// and what its second play takes more, another page's: half a core, as the two plays take two between them on the same
// game, with one recording at once, with eight and with twelve (#2701), and 170 MB of memory with eight, 270 with one
const CORES_TWICE = 0.5, BYTES_TWICE = 250e6;
// left alone for whatever else is running
const BYTES_KEPT = 1e9;

/**
 * How many to play at once, of `wanted` recordings, on a computer with `cores`, of which `load` are busy, and `free`
 * bytes of memory, each `twice` when it has a second play. `asked`, from --at-once, is taken as it is. Always at least one.
 */
export function roomFor({ cores, load, free, wanted, asked, twice = false }) {
  if (asked !== undefined) {
    if (!/^[1-9]\d*$/.test(String(asked))) throw new Error('--at-once takes how many recordings to play at the same time, such as 4.');
    return Math.max(1, Math.min(Number(asked), wanted));
  }
  const byCores = Math.floor(Math.max(0, cores - load) / (CORES_EACH + (twice ? CORES_TWICE : 0)));
  const byMemory = Math.floor((free - BYTES_KEPT) / (BYTES_EACH + (twice ? BYTES_TWICE : 0)));
  return Math.max(1, Math.min(MOST, wanted, byCores, byMemory));
}

/** How many cores this computer's programs keep busy, by the last minute's average, which Windows doesn't keep. What a
 *  tool builds counts in it for a while after, so one that builds before it plays asks before it builds anything. */
export const busyCores = () => (process.platform === 'win32' ? 0 : os.loadavg()[0]);

// the memory programs can still have: on Linux what the kernel says is available, which counts what it would give
// back from its own caches, and elsewhere what's free
export function freeMemory() {
  try {
    const kilobytes = /^MemAvailable:\s+(\d+) kB$/m.exec(readFileSync('/proc/meminfo', 'utf8'))?.[1];
    if (kilobytes) return Number(kilobytes) * 1024;
  } catch {
    // not Linux
  }
  return os.freemem();
}

/**
 * Computes a hardware-adaptive worker count bounded by CPU cores, current load, and available RAM.
 * Keeps a RAM reserve (capped at 20% of total memory so 4 GB laptops are not unfairly throttled) and
 * always returns at least 1 so low-end machines never freeze or swap while multi-core machines scale up.
 */
export function hardwareJobs({
  wanted = Infinity,
  max = 8,
  coresEach = 1,
  bytesEach = 250 * 1024 * 1024,
  bytesKept = 600 * 1024 * 1024,
  asked,
  envVar = 'DP_JOBS',
  cores = os.availableParallelism(),
  load = busyCores(),
  free = freeMemory(),
  total = os.totalmem(),
} = {}) {
  const fromEnv = asked !== undefined ? asked : (process.env[envVar] ?? process.env.DP_BUILD_JOBS);
  if (fromEnv !== undefined && fromEnv !== '') {
    const parsed = Number(fromEnv);
    if (Number.isFinite(parsed) && parsed >= 1) return Math.max(1, Math.min(Math.floor(parsed), wanted));
  }
  const reserve = Math.min(bytesKept, Math.floor(Math.max(0, total) * 0.2));
  const byCores = Math.max(1, Math.floor(Math.max(1, cores - Math.max(0, load)) / coresEach));
  const byMemory = Math.floor(Math.max(0, free - reserve) / bytesEach);
  return Math.max(1, Math.min(max, wanted, byCores, byMemory));
}

/** How many of `wanted` recordings to play at once on this computer, as it is now, each with a second play beside it
 *  when `twice` (follow.mjs). `load` is how many of its cores were busy before the tool built anything. */
export const atOnce = ({ wanted, asked, twice = false, load = busyCores() }) => roomFor({ cores: os.availableParallelism(), load, free: freeMemory(), wanted, asked, twice });
