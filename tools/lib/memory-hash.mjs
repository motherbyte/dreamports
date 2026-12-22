// The hash of a game's work memory after a frame, the one the program that plays the original works out (FNV-1a over
// every byte, gba/original.c). A byte at a time it's a multiplication after another, which for a Game Boy Advance game
// took as long as a ninth of a proof's play, and most of that memory is the same as the frame before (#2666).
//
// FNV-1a's xor touches only the lowest byte of the hash. So what a block of bytes does to a hash is to multiply it by
// the prime once for each byte, and add a number that only the block and the lowest byte the hash came in with decide.
// That number is worked out byte by byte once, and kept until a byte of the block changes, which every one of them is
// looked at for. So the hash is always the one the plain way gives, not nearly always.

/** What hashes a game's stretches of work memory: hash(which, bytes, hash) goes on from `hash` over `bytes`, a
 *  Uint8Array of the stretch `which` as the frame left it, and gives the hash after it, as a signed number. The page
 *  that plays the game is given this function's text, so it uses nothing from outside itself. */
export function makeMemoryHash() {
  const PRIME = 0x01000193, stretches = [];
  // a large memory's blocks are larger, so that what's kept of them stays small beside it
  const open = length => {
    const size = length >= 0x400000 ? 4096 : 1024, blocks = Math.floor(length / size);
    let across = 1;
    for (let i = 0; i < size; i++) across = Math.imul(across, PRIME);
    // each block's bytes as they were last, how many times it has changed, and for each lowest byte the number it adds
    // with the change that was worked out after
    return { length, size, blocks, across, last: new Int32Array(blocks * size / 4), changes: new Uint32Array(blocks).fill(1), adds: new Int32Array(blocks * 256), known: new Uint32Array(blocks * 256) };
  };
  const plain = (bytes, from, to, hash) => {
    for (let i = from; i < to; i++) hash = Math.imul(hash ^ bytes[i], PRIME);
    return hash;
  };
  return (which, bytes, hash) => {
    // words are only read where they start on one
    if (bytes.byteOffset % 4) return plain(bytes, 0, bytes.length, hash);
    if (stretches[which]?.length !== bytes.length) stretches[which] = open(bytes.length);
    const { size, blocks, across, last, changes, adds, known } = stretches[which], perBlock = size / 4;
    const words = new Int32Array(bytes.buffer, bytes.byteOffset, last.length);
    for (let block = 0, at = 0; block < blocks; block++, at += perBlock) {
      const end = at + perBlock;
      let word = at;
      while (word < end && words[word] === last[word]) word++;
      if (word < end) {
        for (; word < end; word++) last[word] = words[word];
        changes[block]++;
      }
      const slot = block * 256 + (hash & 255);
      if (known[slot] !== changes[block]) {
        const after = plain(bytes, at * 4, end * 4, hash);
        adds[slot] = after - Math.imul(hash, across);
        known[slot] = changes[block];
        hash = after;
      } else hash = Math.imul(hash, across) + adds[slot] | 0;
    }
    return plain(bytes, blocks * size, bytes.length, hash);
  };
}
