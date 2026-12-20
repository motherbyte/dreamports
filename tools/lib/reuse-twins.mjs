// Cross-game masked-byte twin reuse for `npm run dp -- libraries --reuse`.
// Finds unproven functions in a target version whose masked bytes match a unique
// proven twin in another game on the same console, rewrites the doc-comment address,
// and discovers consistent literal-pool address mappings for GBA games.
// Every reused twin must still be verified on the target game's own copy with match/twin.

const HEX8 = n => (n >>> 0).toString(16).toUpperCase().padStart(8, '0');
const isGbaPointer = word => {
  const top = word >>> 24;
  return top >= 0x02 && top <= 0x09;
};

/**
 * Rewrites the leading doc-comment address (e.g. `0x08001234`) in a twin's leading
 * comment block from `fromAddress` to `toAddress`.
 */
export function rewriteTwinAddressComment(commentText, fromAddress, toAddress) {
  const fromHex = HEX8(fromAddress);
  const toHex = HEX8(toAddress);
  const re = new RegExp(`0x0*${fromHex.replace(/^0+/, '') || '0'}`, 'i');
  if (re.test(commentText)) return commentText.replace(re, `0x${toHex}`);
  const bare = new RegExp(`\\b0x${fromHex}\\b`, 'i');
  if (bare.test(commentText)) return commentText.replace(bare, `0x${toHex}`);
  return commentText.replace(/\*\/$/, ` (twin of 0x${toHex}) */`);
}

/**
 * Matches unproven functions in `toFunctions` against proven twins in `fromFunctions`
 * using `shortHash(bytes)` and function size.
 * Only unique (size, hash) matches in both source and target are emitted to prevent
 * wrong-symbol matches on tiny stub functions.
 */
export function findReusableTwins({
  console: consoleId = 'gba',
  fromFunctions,
  toFunctions,
  fromRead,
  toRead,
  shortHash,
  provenTwins,
  existingToTwins = new Set(),
  fromAddresses = new Map(),
  toAddresses = new Map(),
}) {
  // Index source proven twins by `${size}\n${hash}`.
  const fromByKey = new Map();
  for (const f of fromFunctions) {
    if (f.bytes) continue;
    const twin = provenTwins.get(f.key);
    if (!twin || !twin.code || (twin.kind !== 'bytes' && twin.kind !== 'memory')) continue;
    const raw = fromRead(f.address, f.size);
    if (!raw || raw.length !== f.size) continue;
    const sig = `${f.size}\n${shortHash(raw)}`;
    if (!fromByKey.has(sig)) fromByKey.set(sig, []);
    fromByKey.get(sig).push({ f, twin, raw });
  }

  // Index target unproven functions by `${size}\n${hash}`.
  const toByKey = new Map();
  for (const f of toFunctions) {
    if (f.bytes || existingToTwins.has(f.key)) continue;
    const raw = toRead(f.address, f.size);
    if (!raw || raw.length !== f.size) continue;
    const sig = `${f.size}\n${shortHash(raw)}`;
    if (!toByKey.has(sig)) toByKey.set(sig, []);
    toByKey.get(sig).push({ f, raw });
  }

  // Build reverse map from GBA source address -> symbol name(s).
  const symAtFromAddr = new Map();
  for (const [sym, addr] of fromAddresses) {
    const unsigned = addr >>> 0;
    if (!symAtFromAddr.has(unsigned)) symAtFromAddr.set(unsigned, []);
    symAtFromAddr.get(unsigned).push(sym);
  }

  const matched = [];
  const addrProposals = new Map(); // sym -> Set<hex8>
  const skippedAmbiguous = [];

  for (const [sig, toList] of toByKey) {
    const fromList = fromByKey.get(sig);
    if (!fromList || !fromList.length) continue;
    if (toList.length !== 1 || fromList.length !== 1) {
      skippedAmbiguous.push({ sig, fromCount: fromList.length, toCount: toList.length });
      continue;
    }
    const src = fromList[0];
    const dst = toList[0];
    const comment = src.twin.comment
      ? rewriteTwinAddressComment(src.twin.comment, src.f.address, dst.f.address)
      : `/** ${src.twin.name}, 0x${HEX8(dst.f.address)}: reused from matching bytes. */`;
    const code = `${comment}\n${src.twin.code}`;
    matched.push({
      fromAddress: src.f.address,
      toAddress: dst.f.address,
      fromKey: src.f.key,
      toKey: dst.f.key,
      size: dst.f.size,
      name: src.twin.name,
      kind: src.twin.kind,
      code,
    });

    if (consoleId === 'gba') {
      for (let i = 0; i + 3 < src.raw.length; i += 4) {
        const fw = src.raw.readUInt32LE(i);
        const tw = dst.raw.readUInt32LE(i);
        if (!isGbaPointer(fw) || !isGbaPointer(tw)) continue;
        const syms = symAtFromAddr.get(fw) ?? symAtFromAddr.get(fw & ~1) ?? [];
        for (const sym of syms) {
          if (toAddresses.has(sym)) continue;
          if (!addrProposals.has(sym)) addrProposals.set(sym, new Set());
          addrProposals.get(sym).add(HEX8(tw));
        }
      }
    }
  }

  matched.sort((a, b) => a.toAddress - b.toAddress);

  const discoveredAddresses = {};
  const conflictedAddresses = [];
  for (const [sym, targets] of [...addrProposals.entries()].sort(([a], [b]) => a.localeCompare(b))) {
    if (targets.size === 1) discoveredAddresses[sym] = [...targets][0];
    else conflictedAddresses.push(sym);
  }

  return {
    matched,
    discoveredAddresses,
    conflictedAddresses,
    skippedAmbiguous: skippedAmbiguous.length,
    totalBytes: matched.reduce((sum, item) => sum + item.size, 0),
  };
}
