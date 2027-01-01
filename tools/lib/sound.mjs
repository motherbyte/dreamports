// What prove counts as the same sound (tools/README.md#how-sound-is-compared). Both play the console's own mix,
// every 256 cycles, in its 10-bit units: the original as mGBA mixes it (gba/original.c), the Dreamport as the kit's
// sound engine does on the page (kit/gba/proof.js). They never match sample for sample, even when the game is
// right: the console makes each frame's sound at its own moment in the frame, where the game's sound library runs,
// and the kit at the frame's start, so the two are a fraction of a frame apart, and the parts of a sound by
// different fractions.
//
// So a frame's sound is compared by how loud it is in each of eight bands of pitches, an octave wide, from 125 Hz
// to 16 kHz, on each side, measured over the frame with the one before and the one after. It's the same when every
// band is within TOLERANCE dB of the original's, a band quieter than one of the console's 10-bit steps counting as
// silent; when one is silent in every band and the other isn't, it differs. The original's sound is taken from as
// far as a frame before or after, wherever it's closest.
//
// One thing is let through: a dip. When two of the console's voices play the same note, such as a square wave and a
// sampled instrument, they cancel each other for a moment, and when depends on where the square wave is in its wave,
// which every write to it since the console was switched on has moved. A Dreamport can't have that to the cycle, so
// its voices cancel at other moments than the original's. A dip is a frame where only that note's band, alone or with
// those next to it, is further than TOLERANCE away, on each side, and no further than DIP dB. It counts as the same
// for up to DIP_FRAMES frames in a row, after at least as many frames that were the same; a longer run differs from
// there on, and so does one that follows a difference.

/** How far apart two bands' loudness may be, in dB, for a frame's sound to be the same: 10 dB is what listeners
 *  hear as twice or half as loud. Sonic Advance Dreamport's frames are at most 6.8 dB from the original's. */
export const TOLERANCE = 10;
/** How far a band may be in a dip, in dB: Sonic Advance Dreamport's are at most 14.4 dB away. */
export const DIP = 16;
/** How many frames in a row may be a dip: an eighth of a second. Sonic Advance Dreamport's last 6 at most. */
export const DIP_FRAMES = 8;
/** The bands' middle pitches, in Hz. */
export const BANDS = [125, 250, 500, 1000, 2000, 4000, 8000, 16000];
const STEP = 16;              // the steps it's looked for in
const WIDE = 1;               // the frames either side a frame's sound is measured with
/** How many frames either side of a frame its sound reaches into, measured with its neighbours and looked for a
 *  frame away: the sound of frames this close to a stretch only the original has isn't compared. */
export const NEAR = WIDE + 1;

/**
 * Makes a filter for each band and side, which runs on through a whole recording's sound, frame after frame. It's
 * one function with nothing from outside it, so prove runs the same code in the Dreamport's page (in-page.js).
 * `filter(samples, energies, each)` takes a frame's samples (left and right, interleaved) and adds each band's energy
 * in them to `energies`: 16 numbers, the left side's bands, then the right's. With `each`, it also writes each
 * sample's energy in each band there, band k's at each[k * n + i] for the frame's sample i of n.
 */
export function makeFilter(rate = 65536) {
  const centres = [125, 250, 500, 1000, 2000, 4000, 8000, 16000];
  // a band-pass of an octave around each band's middle (Robert Bristow-Johnson's, peak gain 1)
  const filters = centres.map(centre => {
    // a console whose sound stops short of this band has nothing in it
    if (centre >= rate * 0.495) return [0, 0, 0, 0];
    const w = 2 * Math.PI * centre / rate, alpha = Math.sin(w) / (2 * Math.SQRT2), a0 = 1 + alpha;
    return [alpha / a0, -alpha / a0, -2 * Math.cos(w) / a0, (1 - alpha) / a0];
  });
  const state = new Float64Array(centres.length * 2 * 4);
  return (samples, energies, each) => {
    const n = samples.length / 2;
    for (let side = 0; side < 2; side++) {
      for (let band = 0; band < centres.length; band++) {
        const [b0, b2, a1, a2] = filters[band], k = side * centres.length + band, at = k * 4;
        let x1 = state[at], x2 = state[at + 1], y1 = state[at + 2], y2 = state[at + 3], sum = 0;
        for (let i = 0; i < n; i++) {
          const x = samples[i * 2 + side], y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
          x2 = x1; x1 = x; y2 = y1; y1 = y;
          sum += y * y;
          if (each) each[k * n + i] = y * y;
        }
        state[at] = x1; state[at + 1] = x2; state[at + 2] = y1; state[at + 3] = y2;
        energies[k] += sum;
      }
    }
  };
}

const KEYS = BANDS.length * 2;
// how far apart two levels are, in dB, a level under one step counting as one step
const apart = (a, b) => Math.abs(20 * Math.log10(Math.max(a, 1) / Math.max(b, 1)));
// whether the bands further than TOLERANCE away are, on each side, one band alone or with those next to it, as a note
// is: the filters let a note into the band either side of its own
function narrow(dBs) {
  for (let side = 0; side < 2; side++) {
    let first = -1, last = -1;
    for (let band = 0; band < BANDS.length; band++) {
      if (dBs[side * BANDS.length + band] <= TOLERANCE) continue;
      if (first < 0) first = band;
      last = band;
    }
    if (last - first > 2) return false;
  }
  return true;
}

/**
 * Gets the original's sound ready to compare the Dreamport's with, frame by frame. `original` is the original's
 * sound as runOriginal gives it: { lengths, read(frame) }, how many samples each frame has and each frame's, left and
 * right, read as they're needed. Returns `compare(dreamport, originalOf, f)`, which compares the Dreamport's frame `f`,
 * from the first to the last: `dreamport` holds its frames so far, each { energies, samples }, each band's energy in it
 * (from makeFilter) and how many samples it had, and `originalOf` the original's frame each of them is compared with.
 * It needs the frame after `f` too, unless `f` is the last. It returns null when the frame's sound is the same, or else
 * how it differs where the original's is closest: { side, band, original, dreamport, dB }, the band furthest apart, with
 * how loud each one is there, in the console's 10-bit steps, and `silent`, 'dreamport' or 'original', when that one is
 * silent and the other isn't. `machine` is the console, with its `sound` and `frame` (kit/consoles.js). A dip counts as
 * the same, and `compare.dips` lists the frames that were one.
 *
 * `compare.ahead(originalOf, next, last)` goes through the original's sound as far as frame `last` needs it, `next`
 * being the first frame not compared yet, so prove does it while the Dreamport plays those frames. What `compare` then
 * finds is the same. `ahead` is how many frames that can be.
 */
export function soundOf(original, machine = { sound: 65536, frame: [280896, 16777216] }, { ahead = 0 } = {}) {
  // how far the original's sound is looked for, before or after the frame's, in samples: a frame
  const FRAME = machine.sound * machine.frame[0] / machine.frame[1], REACH = Math.round(FRAME);
  const { lengths } = original, starts = new Float64Array(lengths.length + 1);
  // The page's filters start with the Dreamport's first frame, having heard nothing before it, so the original's start
  // again at the frame that one is heard against: the same sound is then heard the same from the first frame on. A
  // console that's silent before then is heard as before, and one that isn't, as a Game Boy, whose first sound channel
  // holds a level from power-on, has no ring at the first frame on one side alone. `coldFrom` is that frame.
  let filter = makeFilter(machine.sound), coldFrom = null;
  for (let g = 0; g < lengths.length; g++) starts[g + 1] = starts[g] + lengths[g];
  const blocks = Math.ceil(starts[lengths.length] / STEP) + 1;
  // the original's energy in each band up to the end of each block of STEP samples. A long recording has millions of
  // them, and a frame only looks about a frame either way, so only the last few frames' are held, and those read ahead
  const HELD = Math.ceil((16 + ahead) * FRAME / STEP), gathered = new Float64Array(KEYS * HELD), open = new Float64Array(KEYS), energies = new Float64Array(KEYS);
  let each = new Float64Array(KEYS * Math.ceil(FRAME + 1)), read = 0, block = 1, ended = 0;
  const close = () => {
    for (let k = 0; k < KEYS; k++) {
      gathered[k * HELD + block % HELD] = open[k] + gathered[k * HELD + (block - 1) % HELD];
      open[k] = 0;
    }
    ended = block++;
  };
  // the next frame of the original's sound
  const gather = () => {
    const samples = original.read(read), n = lengths[read];
    if (read === coldFrom) filter = makeFilter(machine.sound);
    if (each.length < KEYS * n) each = new Float64Array(KEYS * n);
    filter(samples, energies, each);
    for (let i = 0; i < n; i++) {
      const own = Math.floor((starts[read] + i) / STEP) + 1;
      while (block < own) close();
      for (let k = 0; k < KEYS; k++) open[k] += each[k * n + i];
    }
    read++;
  };
  // on through the original's sound until `wanted`, the block a frame looks at last, is gathered
  const reach = wanted => {
    while (ended < wanted && read < lengths.length) gather();
    if (read === lengths.length && ended < blocks - 1) close();
  };

  // the frames let through as dips, and how many in a row the last of them makes
  const dips = [];
  let run = 0, calm = 0, last = -2;
  // how far on the last frame that was the same found its sound
  let lately = 0;
  // a dip is let through only in a run of at most DIP_FRAMES that starts after as many frames the same, so the
  // frames around a sound that is wrong aren't taken for dips
  const settle = (f, kind) => {
    if (f !== last + 1) { run = 0; calm = 0; }
    last = f;
    if (kind === 'same') { run = 0; calm++; return true; }
    const allowed = kind === 'dip' && (run ? run < DIP_FRAMES : calm >= DIP_FRAMES);
    run = allowed ? run + 1 : 0;
    calm = 0;
    if (allowed) dips.push(f);
    return allowed;
  };
  const compare = (dreamport, originalOf, f) => {
    coldFrom ??= originalOf[0];
    // the frame with the one before and the one after, so a sound's quick changes weigh less than what goes on
    const first = Math.max(0, f - WIDE), last = Math.min(dreamport.length - 1, f + WIDE);
    let n = 0;
    const energies = new Float64Array(KEYS);
    for (let h = first; h <= last; h++) {
      n += dreamport[h].samples;
      for (let k = 0; k < KEYS; k++) energies[k] += dreamport[h].energies[k];
    }
    const ours = Array.from(energies, e => Math.sqrt(e / Math.max(1, n))), oursSilent = ours.every(level => level < 1);
    reach(Math.min(blocks - 1, Math.round((starts[originalOf[first]] + REACH) / STEP) + Math.round(n / STEP)));
    let best = null, dip = false;
    // how far the original's sound `shift` samples on is from the frame's: 'same', null with none there, or the worst of it
    const against = shift => {
      const from = Math.round((starts[originalOf[first]] + shift) / STEP), to = from + Math.round(n / STEP);
      if (from < 0 || to >= blocks) return null;
      if (to - from >= HELD / 2 || ended - from >= HELD) throw new Error(`Frame ${f}'s sound is longer than the tools hold of the original's, ${n} samples.`);
      const theirs = Array.from({ length: KEYS }, (_, k) => Math.sqrt(Math.max(0, gathered[k * HELD + to % HELD] - gathered[k * HELD + from % HELD]) / ((to - from) * STEP)));
      const theirsSilent = theirs.every(level => level < 1);
      if (oursSilent && theirsSilent) return 'same';
      let worst = null;
      const dBs = new Float64Array(KEYS);
      for (let k = 0; k < KEYS; k++) {
        const dB = dBs[k] = apart(theirs[k], ours[k]);
        if (!worst || dB > worst.dB) worst = { side: k < BANDS.length ? 'left' : 'right', band: BANDS[k % BANDS.length], original: theirs[k], dreamport: ours[k], dB };
      }
      // one silent and the other not always differs; otherwise every band close enough is the same
      const silent = oursSilent ? 'dreamport' : theirsSilent ? 'original' : null;
      if (!silent && worst.dB <= TOLERANCE) return 'same';
      return { ...worst, silent, score: (silent ? 1000 : 0) + worst.dB, dip: !silent && worst.dB <= DIP && narrow(dBs) };
    };
    // the same anywhere in reach is the same, so where the last frame's was is tried before going through them all
    if (against(lately) === 'same') { settle(f, 'same'); return null; }
    for (let shift = -REACH; shift <= REACH; shift += STEP) {
      const found = against(shift);
      if (found === 'same') { lately = shift; settle(f, 'same'); return null; }
      if (found?.dip) dip = true;
      if (found && (!best || found.score < best.score)) best = found;
    }
    // none of the original's sound to set it against, as an emulator that never gave any
    if (!best && !oursSilent) {
      const k = ours.indexOf(Math.max(...ours));
      best = { side: k < BANDS.length ? 'left' : 'right', band: BANDS[k % BANDS.length], original: 0, dreamport: ours[k], dB: apart(0, ours[k]), silent: 'original' };
    }
    if (settle(f, !best ? 'same' : dip ? 'dip' : 'differs')) return null;
    return {
      side: best.side, band: best.band, original: Math.round(best.original * 10) / 10, dreamport: Math.round(best.dreamport * 10) / 10,
      dB: Math.round(best.dB * 10) / 10, ...(best.silent ? { silent: best.silent } : {}),
    };
  };
  compare.dips = dips;
  compare.ahead = (originalOf, next, last) => {
    coldFrom ??= originalOf[0];
    // never so far that what the next frame looks at first would be let go of
    const oldest = Math.round((starts[originalOf[Math.max(0, next - WIDE)]] - REACH) / STEP);
    while (read < lengths.length && read <= originalOf[last] && Math.floor(starts[read + 1] / STEP) + 2 - oldest < HELD) gather();
  };
  return compare;
}

/** What `compare` found different in a frame's sound, in words. */
export function soundSaid({ side, band, original, dreamport, dB, silent }) {
  const where = `around ${band.toLocaleString('en')} Hz, on the ${side}`;
  return silent === 'dreamport' ? `the Dreamport is silent, and the original ${original} steps loud ${where}`
    : silent === 'original' ? `the original is silent, and the Dreamport ${dreamport} steps loud ${where}`
      : `${where}, the original is ${original} steps loud and the Dreamport ${dreamport}, ${dB} dB apart`;
}

// A PlayStation 2 game's sound is proven exactly instead (docs/STANDARD.md): each frame, what the game gave the sound
// chip, its sound list, hashed as its draw list is, and the samples the chip mixed of it, every one the same as the
// original's in its emulator (kit/ps2/c/spu2.c, tools/libretro/play.patch).

/** A frame's samples, left and right, as their 16-bit bytes hashed (FNV-1a), as the page hashes the Dreamport's
 *  (in-page.js). */
export function samplesHash(bytes) {
  const view = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  let hash = 0x811C9DC5;
  for (let i = 0; i < view.length; i++) hash = Math.imul(hash ^ view[i], 0x01000193) >>> 0;
  return hash >>> 0;
}

/**
 * soundOf's counterpart for a console whose sound is proven by sound lists: `original` is what runReference gives as
 * `soundLists`, and `compare(dreamport, originalOf, f)` takes the page's frames, each with its `list`, `listCount`,
 * `exact` and `exactCount`, and gives null when frame f's list and samples are the original frame's, or what differs.
 * Nothing is let through, so it never has dips.
 */
export function soundListsOf(original) {
  const compare = (dreamport, originalOf, f) => {
    const own = dreamport[f], g = originalOf[f];
    if (own?.list === undefined) return { exact: true, by: 'list', original: { list: original.hashes[g], things: original.counts[g] }, dreamport: null };
    if (own.list !== original.hashes[g] || own.listCount !== original.counts[g]) {
      return { exact: true, by: 'list', original: { list: original.hashes[g], things: original.counts[g] }, dreamport: { list: own.list, things: own.listCount } };
    }
    if (own.exact !== original.samples.hashes[g] || own.exactCount !== original.samples.pairs[g]) {
      return { exact: true, by: 'samples', original: { samples: original.samples.pairs[g] }, dreamport: { samples: own.exactCount } };
    }
    return null;
  };
  compare.dips = [];
  return compare;
}
