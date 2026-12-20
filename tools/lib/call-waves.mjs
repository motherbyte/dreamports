// Bottom-up call-graph wave planner for `npm run dp -- proofs --waves`.
// Extracts direct call edges from original function bytes, collapses mutual
// recursion with Tarjan's strongly connected components algorithm, and assigns
// unproven functions to waves starting with leaves (wave 1).

const isGbaPointerTop = top => (top >= 0x08 && top <= 0x09);

/**
 * Extracts target function addresses called from one function's machine-code bytes.
 * Only addresses present in `validAddresses` (excluding self if desired by caller) are returned.
 */
export function callsInBytes({ console: consoleId, address, bytes, validAddresses = null }) {
  const out = new Set();
  if (!bytes || bytes.length === 0) return out;
  const keep = target => {
    const t = target >>> 0;
    if (!validAddresses) return true;
    return validAddresses.has(t) || validAddresses.has(t & ~1);
  };
  const record = target => {
    const t = target >>> 0;
    if (validAddresses) {
      if (validAddresses.has(t)) out.add(t);
      else if (validAddresses.has(t & ~1)) out.add(t & ~1);
    } else {
      out.add(t);
    }
  };

  if (consoleId === 'gba' || consoleId === 'nds') {
    // Thumb BL instruction pairs: high half 0xF000..0xF7FF, low half 0xF800..0xFFFF (or BLX 0xE800..0xEFFF).
    for (let i = 0; i + 3 < bytes.length; i += 2) {
      const high = bytes.readUInt16LE(i);
      const low = bytes.readUInt16LE(i + 2);
      if ((high & 0xF800) === 0xF000 && ((low & 0xF800) === 0xF800 || (low & 0xF800) === 0xE800)) {
        const offset = (((high & 0x7FF) << 12) | ((low & 0x7FF) << 1)) << 9 >> 9;
        const target = (address + i + 4 + offset) >>> 0;
        if (keep(target & ~1)) record(target & ~1);
      }
    }
    // ARM BL words and 4-byte aligned literal-pool function pointers.
    for (let i = 0; i + 3 < bytes.length; i += 4) {
      const word = bytes.readUInt32LE(i);
      if (((word >>> 24) & 0x0F) === 0x0B) {
        const imm24 = (word & 0x00FFFFFF) << 8 >> 6;
        const target = (address + i + 8 + imm24) >>> 0;
        if (keep(target)) record(target);
      } else if (isGbaPointerTop(word >>> 24) && keep(word & ~1)) {
        record(word & ~1);
      }
    }
    return out;
  }

  if (consoleId === 'ps1' || consoleId === 'n64' || consoleId === 'ps2') {
    const bigEndian = consoleId === 'n64';
    for (let i = 0; i + 3 < bytes.length; i += 4) {
      const word = bigEndian ? bytes.readUInt32BE(i) : bytes.readUInt32LE(i);
      if ((word >>> 26) === 3) {
        const pcNext = (address + i + 4) >>> 0;
        const target = ((pcNext & 0xF0000000) | ((word & 0x03FFFFFF) << 2)) >>> 0;
        if (keep(target)) record(target);
      }
    }
    return out;
  }

  if (consoleId === 'gamecube') {
    for (let i = 0; i + 3 < bytes.length; i += 4) {
      const word = bytes.readUInt32BE(i);
      if ((word >>> 26) === 18 && (word & 1) === 1) {
        const li = ((word & 0x03FFFFFC) << 6) >> 6;
        const target = (address + i + li) >>> 0;
        if (keep(target)) record(target);
      }
    }
    return out;
  }

  if (consoleId === 'nes') {
    // 6502 JSR abs (0x20 lo hi): match raw target or bank-masked ROM offset when validAddresses holds offsets.
    for (let i = 0; i + 2 < bytes.length; i++) {
      if (bytes[i] === 0x20) {
        const target = bytes.readUInt16LE(i + 1);
        if (keep(target)) record(target);
      }
    }
    return out;
  }

  if (consoleId === 'snes') {
    for (let i = 0; i + 2 < bytes.length; i++) {
      if (bytes[i] === 0x20) {
        const target = (address & 0xFF0000) | bytes.readUInt16LE(i + 1);
        if (keep(target)) record(target);
        else if (keep(bytes.readUInt16LE(i + 1))) record(bytes.readUInt16LE(i + 1));
      } else if (bytes[i] === 0x22 && i + 3 < bytes.length) {
        const target = bytes[i + 1] | (bytes[i + 2] << 8) | (bytes[i + 3] << 16);
        if (keep(target)) record(target);
      }
    }
    return out;
  }

  return out;
}

// Tarjan's strongly connected components algorithm on graph Map<string, Set<string>>.
function stronglyConnectedComponents(nodes, adj) {
  let index = 0;
  const indices = new Map();
  const lowlink = new Map();
  const onStack = new Set();
  const stack = [];
  const sccs = [];

  const strongConnect = v => {
    indices.set(v, index);
    lowlink.set(v, index);
    index++;
    stack.push(v);
    onStack.add(v);

    for (const w of adj.get(v) ?? []) {
      if (!indices.has(w)) {
        strongConnect(w);
        lowlink.set(v, Math.min(lowlink.get(v), lowlink.get(w)));
      } else if (onStack.has(w)) {
        lowlink.set(v, Math.min(lowlink.get(v), indices.get(w)));
      }
    }

    if (lowlink.get(v) === indices.get(v)) {
      const comp = [];
      for (;;) {
        const w = stack.pop();
        onStack.delete(w);
        comp.push(w);
        if (w === v) break;
      }
      sccs.push(comp);
    }
  };

  for (const v of nodes) {
    if (!indices.has(v)) strongConnect(v);
  }
  return sccs;
}

/**
 * Orders unproven functions into bottom-up waves starting with leaf functions (wave 1).
 * Mutually recursive functions are grouped into one cyclic SCC at their shared wave.
 * @param {{ console: string, functions: Array<{ key: string, address: number, size: number, name?: string }>, provenKeys?: Set<string>, readBytes?: ((f: object) => Buffer|null)|null }} input
 * @returns {{ waves: Array<{ wave: number, functions: Array<object>, cyclic: boolean }>, totalUnproven: number }}
 */
export function planCallWaves({ console: consoleId, functions, provenKeys = new Set(), readBytes = null }) {
  const unproven = functions.filter(f => !provenKeys.has(f.key));
  if (!unproven.length) return { waves: [], totalUnproven: 0 };

  const byKey = new Map(unproven.map(f => [f.key, f]));
  const byAddr = new Map();
  for (const f of unproven) {
    if (!byAddr.has(f.address)) byAddr.set(f.address, []);
    byAddr.get(f.address).push(f.key);
  }
  const validAddresses = new Set(byAddr.keys());
  const keys = unproven.map(f => f.key);
  const adj = new Map(keys.map(k => [k, new Set()]));

  if (typeof readBytes === 'function') {
    for (const f of unproven) {
      let bytes = null;
      try {
        bytes = readBytes(f);
      } catch {
        bytes = null;
      }
      if (!bytes || !bytes.length) continue;
      for (const targetAddr of callsInBytes({ console: consoleId, address: f.address, bytes, validAddresses })) {
        for (const calleeKey of byAddr.get(targetAddr) ?? []) {
          if (calleeKey !== f.key) adj.get(f.key).add(calleeKey);
        }
      }
    }
  }

  const sccs = stronglyConnectedComponents(keys, adj);
  const compOf = new Map();
  sccs.forEach((comp, id) => {
    for (const k of comp) compOf.set(k, id);
  });

  // Tarjan emits sink SCCs (no outgoing edges to unvisited SCCs) first, so
  // iterating in emitted order computes leaf-first depths without recursion.
  const waveOfComp = new Array(sccs.length).fill(1);
  const isCyclicComp = sccs.map(comp => comp.length > 1);
  for (let id = 0; id < sccs.length; id++) {
    let maxChild = 0;
    for (const k of sccs[id]) {
      for (const callee of adj.get(k)) {
        const cid = compOf.get(callee);
        if (cid !== id && waveOfComp[cid] > maxChild) maxChild = waveOfComp[cid];
      }
    }
    waveOfComp[id] = maxChild + 1;
  }

  const buckets = new Map();
  const cyclicWaves = new Set();
  for (let id = 0; id < sccs.length; id++) {
    const w = waveOfComp[id];
    if (!buckets.has(w)) buckets.set(w, []);
    for (const k of sccs[id]) buckets.get(w).push(byKey.get(k));
    if (isCyclicComp[id]) cyclicWaves.add(w);
  }

  const waves = [...buckets.keys()]
    .sort((a, b) => a - b)
    .map(w => ({
      wave: w,
      functions: buckets.get(w).sort((a, b) => a.address - b.address || a.key.localeCompare(b.key)),
      cyclic: cyclicWaves.has(w),
    }));
  return { waves, totalUnproven: unproven.length };
}
