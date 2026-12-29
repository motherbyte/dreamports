// What a function check goes on from (../ps2/twin.mjs): a call for each way through the function that any took, and
// small changes to them. A call made up from nothing gets pointers to places no other call used, so
// what it reads there is all 0, and a way that takes two things at once, such as one exact number in an argument and
// another in memory, is met only by chance. From a call that already had one of them, the other is one change away.
// It knows nothing of any console: a call is its arguments and the values put in memory for it.

// how many ways through a function a call is kept for, the newest ones, how many of the places a call read are kept,
// and how many values a call may have put in memory for it
const MOST_WAYS = 64, MOST_READS = 256, MOST_CHANGES = 128;

/** The calls to go on from, chosen by `below(n)`, a number under n. */
export function variations(below) {
  let kept = new Map(), newest = null, last = null;
  return {
    /** Forgets them all, as when calls start from another memory. */
    clear() { kept = new Map(); newest = last = null; },
    /** Keeps a call, { args, changes, reads }, each read [address, bytes, value], for the way it took, `way` naming all
     *  that ran in it. The first call of a way isn't always one to go on from, as when it was given the same pointer
     *  twice, so now and then another that took the same way has its place. */
    keep(call, way) {
      // one that's given nothing and reads nothing has nothing to change
      if (!call.args.length && !call.reads.length) return;
      last = { ...call, reads: call.reads.slice(0, MOST_READS) };
      if (!kept.has(way)) {
        if (kept.size === MOST_WAYS) kept.delete(kept.keys().next().value);
        newest = way;
      } else if (below(4)) return;
      kept.set(way, last);
    },
    /** A call to go on from, half the time, and null when the next is to be made up from nothing: one of the way found
     *  last, of any way kept, or the last one made. */
    next() {
      if (!last || below(2)) return null;
      const from = below(4);
      return from === 0 ? last : from === 1 ? kept.get(newest) ?? last : [...kept.values()][below(kept.size)];
    },
    /** `call` with a little of it changed, as { args, changes }: one argument, `argument(k, args)` giving its new
     *  value, a few of the places it read, `value(bytes, call)` giving theirs, or both. */
    vary(call, { argument, value }) {
      const args = [...call.args], changes = new Map(call.changes.map(change => [change[0], change]));
      const way = !args.length ? 1 : !call.reads.length ? 0 : below(3);
      if (way !== 1) {
        const k = below(args.length);
        args[k] = argument(k, args);
      }
      if (way !== 0) {
        // mostly one to three places, and now and then about half of them, as a sum of many values takes
        const few = Array.from({ length: 1 + below(3) }, () => call.reads[below(call.reads.length)]);
        for (const [address, bytes] of below(4) ? few : [few[0], ...call.reads.filter(() => below(2))]) {
          changes.set(address, [address, bytes, value(bytes, call)]);
        }
      }
      return { args, changes: [...changes.values()].slice(-MOST_CHANGES) };
    },
  };
}
