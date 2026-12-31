// Deterministic local C draft lifter for `npm run dp -- read --draft`.
// Turns disassembly text produced by `read.mjs` into readable, structurally complete
// C drafts for GBA (Thumb and ARM), MIPS (PS1, N64, PS2), PowerPC (GameCube),
// and 6502/65816 (NES, SNES) so every path is preserved with minimal manual transcription.
//
// Drafts are scratch files written to `.dreamports/read/<game>/<key>.c` (never committed
// directly). Every twin still must pass `match` or `twin` and `prove`.

const HEX8 = n => (n >>> 0).toString(16).toUpperCase().padStart(8, '0');
const HEX4 = n => (n & 0xFFFF).toString(16).toUpperCase().padStart(4, '0');
const VALID_IDENT = /^[A-Za-z_][A-Za-z0-9_]*$/;

const isGbaIo = addr => addr >= 0x04000000 && addr <= 0x040003FF;
const isGbaRamOrRom = addr => (addr >= 0x02000000 && addr < 0x02040000) || (addr >= 0x03000000 && addr < 0x03008000) || (addr >= 0x08000000 && addr < 0x0E000000);
const isMipsData = addr => (addr >= 0x80000000 && addr < 0x80800000) || (addr >= 0x00100000 && addr < 0x02000000);

function parseNum(raw) {
  if (!raw) return null;
  const s = raw.trim().replace(/^#/, '');
  if (/^-?0x[0-9a-f]+$/i.test(s)) return parseInt(s, 16);
  if (/^\$[0-9a-f]+$/i.test(s)) return parseInt(s.slice(1), 16);
  if (/^-?\d+$/.test(s)) return parseInt(s, 10);
  return null;
}

function fmtImm(n, { signed = false, hex = false } = {}) {
  if (n === null || Number.isNaN(n)) return '0';
  if (signed && n < 0) return `-${Math.abs(n)}`;
  if (hex || Math.abs(n) >= 0x100) return `0x${(n >>> 0).toString(16).toUpperCase()}u`;
  return String(n);
}

function safeIdent(candidate, fallback) {
  if (typeof candidate === 'string' && VALID_IDENT.test(candidate)) return candidate;
  return fallback;
}

function makeResolver({ consoleId, knownAddresses, knownTwins, codeMapNames }) {
  const missingAddresses = {};
  const lookupMap = (map, addr) => {
    if (!map) return null;
    if (map.has(addr)) return map.get(addr);
    const even = addr & ~1;
    if (even !== addr && map.has(even)) return map.get(even);
    return null;
  };
  return {
    missingAddresses,
    resolve(addr, { isCall = false } = {}) {
      const unsigned = addr >>> 0;
      const even = (unsigned & ~1) >>> 0;
      if (consoleId === 'gba' && isGbaIo(unsigned)) {
        return { name: null, isIo: true, address: unsigned };
      }
      const twinName = isCall ? lookupMap(knownTwins, unsigned) : null;
      if (twinName && VALID_IDENT.test(twinName)) {
        return { name: twinName, isIo: false, address: unsigned };
      }
      const addrName = lookupMap(knownAddresses, unsigned);
      if (addrName && VALID_IDENT.test(addrName)) {
        return { name: addrName, isIo: false, address: unsigned };
      }
      const mappedName = lookupMap(codeMapNames, unsigned);
      if (isCall || mappedName) {
        const name = safeIdent(mappedName, `sub_${HEX8(even)}`);
        if (!isCall) missingAddresses[name] = HEX8(unsigned);
        else if (!twinName && !addrName) missingAddresses[name] = HEX8(consoleId === 'gba' ? (even | 1) : unsigned);
        return { name, isIo: false, address: unsigned };
      }
      const prefix = consoleId === 'gba' ? 'gUnknown_' : 'D_';
      const fallback = `${prefix}${HEX8(unsigned)}`;
      missingAddresses[fallback] = HEX8(unsigned);
      return { name: fallback, isIo: false, address: unsigned };
    },
  };
}

// ---------------------------------------------------------------------------
// Condition helpers and control-flow structuring
// ---------------------------------------------------------------------------

function negateCond(cond) {
  const c = cond.trim();
  const rel = /^(.+?)\s*(==|!=|<=|>=|<|>)\s*(.+)$/.exec(c);
  if (rel && !/[&|]{2}/.test(c)) {
    const inv = { '==': '!=', '!=': '==', '<=': '>', '>=': '<', '<': '>=', '>': '<=' }[rel[2]];
    return `${rel[1].trim()} ${inv} ${rel[3].trim()}`;
  }
  const notParen = /^!\((.+)\)$/.exec(c);
  if (notParen) return notParen[1].trim();
  return `!(${c})`;
}

// Compute branch target in-degrees and detect jumps entering a range from outside.
function buildJumpInfo(nodes) {
  const indexOf = new Map();
  const inDegree = new Map();
  const edges = [];
  for (let i = 0; i < nodes.length; i++) {
    const n = nodes[i];
    if (n.label !== undefined && n.label !== null) indexOf.set(n.label, i);
  }
  for (let i = 0; i < nodes.length; i++) {
    const n = nodes[i];
    if (n.target !== undefined && n.target !== null && indexOf.has(n.target)) {
      inDegree.set(n.target, (inDegree.get(n.target) ?? 0) + 1);
      edges.push([i, indexOf.get(n.target)]);
    }
  }
  return { indexOf, inDegree, edges };
}

function hasExternalJumpInto(edges, start, end, allowStart = false) {
  for (const [from, to] of edges) {
    if (to >= (allowStart ? start + 1 : start) && to <= end && (from < start || from > end)) {
      return true;
    }
  }
  return false;
}

// Iteratively fold structured do-while loops, if-else diamonds, and single-arm ifs
// while falling back to labels and gotos for any irregular jumps.
function structureNodes(rawNodes) {
  // Each node is { kind: 'stmt'|'branch'|'jump'|'return'|'block', label?, stmts?, cond?, target?, body?, elseBody?, loop? }
  const nodes = rawNodes.map(n => ({ ...n, stmts: n.stmts ? [...n.stmts] : [] }));
  let changed = true;
  let guard = 0;
  while (changed && guard++ < 64) {
    changed = false;
    const { indexOf, inDegree, edges } = buildJumpInfo(nodes);

    // 1. Fold backward do { ... } while (cond); loops.
    for (let i = 0; i < nodes.length; i++) {
      const n = nodes[i];
      if (n.kind !== 'branch' || n.target === null || n.target === undefined) continue;
      const start = indexOf.get(n.target);
      if (start === undefined || start > i) continue;
      if (hasExternalJumpInto(edges, start, i, true)) continue;
      const bodyNodes = nodes.slice(start, i);
      const innerStmts = [...bodyNodes, ...(n.stmts.length ? [{ kind: 'stmt', stmts: n.stmts }] : [])];
      // Clear label on the folded header only if no other jump targets it.
      const keepLabel = (inDegree.get(n.target) ?? 0) > 1 ? n.target : null;
      if (bodyNodes.length) bodyNodes[0] = { ...bodyNodes[0], label: null };
      const folded = {
        kind: 'dowhile',
        label: keepLabel,
        cond: n.cond,
        body: [
          ...bodyNodes.map((b, idx) => (idx === 0 ? { ...b, label: null } : b)),
          ...(n.stmts.length ? [{ kind: 'stmt', stmts: n.stmts }] : []),
        ],
        stmts: [],
      };
      // Preserve inner targets cleanly by checking no jump exits to the folded header.
      const hasInnerSelf = innerStmts.some(x => x.target === n.target);
      if (hasInnerSelf) continue;
      nodes.splice(start, i - start + 1, folded);
      changed = true;
      break;
    }
    if (changed) continue;

    // 2. Fold forward if (cond) { then } else { else } diamonds.
    for (let i = 0; i < nodes.length; i++) {
      const br = nodes[i];
      if (br.kind !== 'branch' || br.target === null || br.target === undefined) continue;
      const elseIdx = indexOf.get(br.target);
      if (elseIdx === undefined || elseIdx <= i + 1) continue;
      if ((inDegree.get(br.target) ?? 0) !== 1) continue;
      const jumpNode = nodes[elseIdx - 1];
      if (jumpNode.kind !== 'jump' || jumpNode.target === null || jumpNode.target === undefined) continue;
      const endIdx = indexOf.get(jumpNode.target);
      if (endIdx === undefined || endIdx <= elseIdx) continue;
      if (hasExternalJumpInto(edges, i + 1, elseIdx - 1)) continue;
      if (hasExternalJumpInto(edges, elseIdx, endIdx - 1, true)) continue;
      const thenBody = nodes.slice(i + 1, elseIdx - 1);
      if (jumpNode.stmts.length) thenBody.push({ kind: 'stmt', stmts: jumpNode.stmts });
      const elseBody = nodes.slice(elseIdx, endIdx).map((b, idx) => (idx === 0 ? { ...b, label: null } : b));
      if (thenBody.some(x => x.target === br.target) || elseBody.some(x => x.target === br.target)) continue;
      const folded = {
        kind: 'if',
        label: br.label ?? null,
        stmts: br.stmts,
        cond: negateCond(br.cond),
        thenBody,
        elseBody,
      };
      nodes.splice(i, endIdx - i, folded);
      changed = true;
      break;
    }
    if (changed) continue;

    // 3. Fold forward single-arm if (cond) { body }.
    for (let i = 0; i < nodes.length; i++) {
      const br = nodes[i];
      if (br.kind !== 'branch' || br.target === null || br.target === undefined) continue;
      const endIdx = indexOf.get(br.target);
      if (endIdx === undefined || endIdx <= i + 1) continue;
      if (hasExternalJumpInto(edges, i + 1, endIdx - 1)) continue;
      const thenBody = nodes.slice(i + 1, endIdx);
      if (thenBody.some(x => x.kind === 'branch' || x.kind === 'jump' ? x.target === br.target : false)) continue;
      const folded = {
        kind: 'if',
        label: br.label ?? null,
        stmts: br.stmts,
        cond: negateCond(br.cond),
        thenBody,
        elseBody: null,
      };
      nodes.splice(i, endIdx - i, folded);
      changed = true;
      break;
    }
  }
  return nodes;
}

function collectUsedLabels(nodes, out = new Set()) {
  for (const n of nodes) {
    if (n.target !== undefined && n.target !== null) out.add(n.target);
    if (n.body) collectUsedLabels(n.body, out);
    if (n.thenBody) collectUsedLabels(n.thenBody, out);
    if (n.elseBody) collectUsedLabels(n.elseBody, out);
  }
  return out;
}

function renderNodes(nodes, usedLabels, indent = '    ', labelFmt = a => `L_${HEX8(a)}`) {
  const lines = [];
  for (const n of nodes) {
    if (n.label !== undefined && n.label !== null && usedLabels.has(n.label)) {
      lines.push(`${labelFmt(n.label)}:`);
    }
    for (const s of n.stmts ?? []) {
      lines.push(`${indent}${s}`);
    }
    if (n.kind === 'branch') {
      lines.push(`${indent}if (${n.cond}) goto ${labelFmt(n.target)};`);
    } else if (n.kind === 'jump') {
      lines.push(`${indent}goto ${labelFmt(n.target)};`);
    } else if (n.kind === 'dowhile') {
      lines.push(`${indent}do {`);
      lines.push(...renderNodes(n.body, usedLabels, `${indent}  `, labelFmt));
      lines.push(`${indent}} while (${n.cond});`);
    } else if (n.kind === 'if') {
      lines.push(`${indent}if (${n.cond}) {`);
      lines.push(...renderNodes(n.thenBody, usedLabels, `${indent}  `, labelFmt));
      if (n.elseBody && n.elseBody.length) {
        lines.push(`${indent}} else {`);
        lines.push(...renderNodes(n.elseBody, usedLabels, `${indent}  `, labelFmt));
      }
      lines.push(`${indent}}`);
    }
  }
  return lines;
}

function formatMissingHeader(missingAddresses) {
  const entries = Object.entries(missingAddresses).sort(([a], [b]) => a.localeCompare(b));
  if (!entries.length) return [];
  return [
    '/* Suggested entries for the file\'s own proof/addresses/<file>.json:',
    ...entries.map(([k, v]) => ` *   "${k}": "${v}",`),
    ' */',
  ];
}

// ---------------------------------------------------------------------------
// GBA (Thumb and ARM) lifter
// ---------------------------------------------------------------------------

const GBA_COND = {
  eq: ['==', false], ne: ['!=', false],
  cs: ['>=', false], hs: ['>=', false],
  cc: ['<', false], lo: ['<', false],
  mi: ['<', true], pl: ['>=', true],
  hi: ['>', false], ls: ['<=', false],
  ge: ['>=', true], lt: ['<', true],
  gt: ['>', true], le: ['<=', true],
};

function gbaCmpCond(cmp, suffix) {
  const spec = GBA_COND[suffix];
  if (!spec) return `/* cond ${suffix} */ 0`;
  const [op, signed] = spec;
  if (!cmp) return `/* flags_${suffix} */ 0`;
  if (cmp.kind === 'tst') {
    const expr = `(${cmp.a} & ${cmp.b})`;
    if (suffix === 'eq') return `${expr} == 0`;
    if (suffix === 'ne') return `${expr} != 0`;
    return `${expr} ${op} 0`;
  }
  if (suffix === 'mi') return `(int32_t)(${cmp.a}${cmp.kind === 'cmn' ? ` + ${cmp.b}` : ` - ${cmp.b}`}) < 0`;
  if (suffix === 'pl') return `(int32_t)(${cmp.a}${cmp.kind === 'cmn' ? ` + ${cmp.b}` : ` - ${cmp.b}`}) >= 0`;
  const lhs = signed ? `(int32_t)${cmp.a}` : cmp.a;
  const rhs = /^\d+$/.test(cmp.b) ? cmp.b : (signed ? `(int32_t)${cmp.b}` : cmp.b);
  if (cmp.kind === 'cmn') return `${lhs} ${op} -(${rhs})`;
  return `${lhs} ${op} ${rhs}`;
}

function normGbaReg(r) {
  const s = r.trim().toLowerCase();
  if (/^r([0-9]|1[0-5])$/.test(s)) return s;
  if (s === 'sl') return 'r10';
  if (s === 'fp') return 'r11';
  if (s === 'ip') return 'r12';
  if (s === 'sp') return 'sp';
  if (s === 'lr') return 'lr';
  if (s === 'pc') return 'pc';
  return s;
}

function gbaTypeOfLoad(op) {
  if (op === 'ldrb' || op === 'strb') return ['uint8_t', false];
  if (op === 'ldrsb') return ['int8_t', true];
  if (op === 'ldrh' || op === 'strh') return ['uint16_t', false];
  if (op === 'ldrsh') return ['int16_t', true];
  return ['uint32_t', false];
}

function liftGba({ key, name, address, text, resolver }) {
  const lines = text.split(/\r?\n/);
  const insns = [];
  const targets = new Set();
  for (const raw of lines) {
    const m = /^([0-9A-F]{8}):\s+(?:[0-9A-F]{4,8}\s+)+\t?(.+)$/.exec(raw);
    if (!m) continue;
    const addr = parseInt(m[1], 16);
    const body = m[2].replace(/\s+@.*$/, '').trim();
    if (/^\.(?:word|hword|byte|short|ascii)\b/i.test(body)) continue;
    const bMatch = /^b([a-z]{2})?\s+0x([0-9A-Fa-f]{8})$/i.exec(body);
    if (bMatch && bMatch[1]?.toLowerCase() !== 'l' && bMatch[1]?.toLowerCase() !== 'x') {
      targets.add(parseInt(bMatch[2], 16));
    }
    insns.push({ addr, body });
  }

  const usedRegs = new Set();
  const stackSlots = new Map();
  const constRegs = new Map();
  let lastCmp = null;
  let hasReturnValue = false;
  const nodes = [];

  const touchReg = r => {
    const nr = normGbaReg(r);
    if (/^r(?:[0-9]|1[0-2])$/.test(nr)) usedRegs.add(nr);
    return nr;
  };
  const slotName = off => {
    const nm = `sp_${off.toString(16).toUpperCase().padStart(2, '0')}`;
    stackSlots.set(nm, off);
    return nm;
  };
  const operandExpr = raw => {
    const s = raw.trim();
    if (s.startsWith('#')) return fmtImm(parseNum(s), { hex: Math.abs(parseNum(s) ?? 0) >= 0x100 });
    return touchReg(s);
  };
  const memAccessExpr = (baseRaw, idxRaw, type) => {
    const base = touchReg(baseRaw);
    const ioBase = constRegs.get(base);
    if (!idxRaw && ioBase !== undefined && isGbaIo(ioBase)) {
      return `*(volatile ${type} *)0x${HEX8(ioBase)}u`;
    }
    const offNum = idxRaw ? parseNum(idxRaw) : 0;
    if (idxRaw && offNum === null) {
      const idx = touchReg(idxRaw);
      return `*(${type} *)(uintptr_t)(${base} + ${idx})`;
    }
    if (!idxRaw || offNum === 0) {
      return `*(${type} *)(uintptr_t)${base}`;
    }
    return `*(${type} *)(uintptr_t)(${base} + ${fmtImm(offNum, { signed: true, hex: Math.abs(offNum) >= 0x100 })})`;
  };

  for (const { addr, body } of insns) {
    const label = targets.has(addr) ? addr : null;
    if (label !== null) {
      constRegs.clear();
    }
    const parts = /^([a-z][a-z0-9.]*)\s*(.*)$/i.exec(body);
    if (!parts) {
      nodes.push({ kind: 'stmt', label, stmts: [`/* ${body} */`] });
      continue;
    }
    const rawOp = parts[1].toLowerCase();
    const rest = parts[2].trim();
    // Strip trailing S flag on Thumb/ARM ALU ops except cmp/cmn/tst/bls/bcs/bhs.
    const isBranchOp = rawOp === 'b' || rawOp === 'bl' || rawOp === 'bx' || rawOp === 'blx' || (rawOp.startsWith('b') && rawOp.length === 3 && Object.hasOwn(GBA_COND, rawOp.slice(1)));
    const op = isBranchOp ? rawOp : rawOp.replace(/^(add|sub|mul|lsl|lsr|asr|and|orr|eor|bic|mov|mvn|neg)s$/, '$1');

    if (op === 'nop') {
      if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
      continue;
    }
    if (op === 'push') {
      if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
      continue;
    }
    if (op === 'pop') {
      if (/\bpc\b/i.test(rest)) {
        nodes.push({ kind: 'return', label, stmts: ['return r0;'] });
        hasReturnValue = true;
      } else if (label !== null) {
        nodes.push({ kind: 'stmt', label, stmts: [] });
      }
      continue;
    }
    if (op === 'bx') {
      const targetReg = normGbaReg(rest);
      if (targetReg === 'lr') {
        nodes.push({ kind: 'return', label, stmts: ['return r0;'] });
        hasReturnValue = true;
      } else {
        touchReg(targetReg);
        nodes.push({ kind: 'return', label, stmts: [`((void (*)(void))(uintptr_t)${targetReg})();`, 'return r0;'] });
      }
      continue;
    }
    if (op === 'blx') {
      const targetReg = touchReg(rest);
      usedRegs.add('r0');
      nodes.push({ kind: 'stmt', label, stmts: [`r0 = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)${targetReg})(r0, r1, r2, r3);`] });
      constRegs.clear();
      continue;
    }
    if (op === 'bl') {
      const tm = /^0x([0-9A-Fa-f]{8})$/.exec(rest);
      if (tm) {
        const target = parseInt(tm[1], 16);
        const sym = resolver.resolve(target, { isCall: true });
        const via = /^_call_via_(r[0-9a-z]+)$/i.exec(sym.name ?? '');
        usedRegs.add('r0');
        if (via) {
          const r = touchReg(via[1]);
          nodes.push({ kind: 'stmt', label, stmts: [`r0 = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)${r})(r0, r1, r2, r3);`] });
        } else {
          nodes.push({ kind: 'stmt', label, stmts: [`r0 = ${sym.name}(r0, r1, r2, r3);`] });
        }
      } else {
        nodes.push({ kind: 'stmt', label, stmts: [`/* ${body} */`] });
      }
      constRegs.clear();
      lastCmp = null;
      continue;
    }
    if (op === 'b') {
      const tm = /^0x([0-9A-Fa-f]{8})$/.exec(rest);
      if (tm) {
        nodes.push({ kind: 'jump', label, target: parseInt(tm[1], 16), stmts: [] });
        continue;
      }
    }
    if (op.startsWith('b') && op.length === 3 && Object.hasOwn(GBA_COND, op.slice(1))) {
      const tm = /^0x([0-9A-Fa-f]{8})$/.exec(rest);
      if (tm) {
        nodes.push({ kind: 'branch', label, cond: gbaCmpCond(lastCmp, op.slice(1)), target: parseInt(tm[1], 16), stmts: [] });
        continue;
      }
    }
    if (op === 'cmp' || op === 'cmn' || op === 'tst') {
      const args = rest.split(',').map(s => s.trim());
      if (args.length === 2) {
        lastCmp = { kind: op, a: operandExpr(args[0]), b: operandExpr(args[1]) };
        if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
        continue;
      }
    }
    if (op === 'mov' || op === 'mvn' || op === 'neg') {
      const args = rest.split(',').map(s => s.trim());
      if (args.length === 2) {
        const rd = touchReg(args[0]);
        const imm = args[1].startsWith('#') ? parseNum(args[1]) : null;
        const rhs = operandExpr(args[1]);
        const expr = op === 'mvn' ? `~${rhs}` : op === 'neg' ? `-(int32_t)${rhs}` : rhs;
        if (op === 'mov' && imm !== null) constRegs.set(rd, imm >>> 0);
        else constRegs.delete(rd);
        nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${expr};`] });
        continue;
      }
    }
    if (['add', 'sub', 'mul', 'lsl', 'lsr', 'asr', 'and', 'orr', 'eor', 'bic'].includes(op)) {
      const args = rest.split(',').map(s => s.trim());
      if (args.length >= 2 && normGbaReg(args[0]) === 'sp' && (op === 'add' || op === 'sub')) {
        if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
        continue;
      }
      if (args.length === 3 && normGbaReg(args[1]) === 'sp' && op === 'add') {
        const rd = touchReg(args[0]);
        const off = parseNum(args[2]) ?? 0;
        constRegs.delete(rd);
        nodes.push({ kind: 'stmt', label, stmts: [`${rd} = (uint32_t)(uintptr_t)&${slotName(off)};`] });
        continue;
      }
      const rd = touchReg(args[0]);
      const a = args.length === 3 ? operandExpr(args[1]) : rd;
      const b = args.length === 3 ? operandExpr(args[2]) : operandExpr(args[1]);
      constRegs.delete(rd);
      let expr;
      if (op === 'add') expr = `${a} + ${b}`;
      else if (op === 'sub') expr = `${a} - ${b}`;
      else if (op === 'mul') expr = `${a} * ${b}`;
      else if (op === 'lsl') expr = `${a} << ${b}`;
      else if (op === 'lsr') expr = `${a} >> ${b}`;
      else if (op === 'asr') expr = `(uint32_t)((int32_t)${a} >> ${b})`;
      else if (op === 'and') expr = `${a} & ${b}`;
      else if (op === 'orr') expr = `${a} | ${b}`;
      else if (op === 'eor') expr = `${a} ^ ${b}`;
      else expr = `${a} & ~(${b})`;
      nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${expr};`] });
      continue;
    }
    if (['ldr', 'ldrh', 'ldrb', 'ldrsh', 'ldrsb'].includes(op)) {
      const lit = /^([^,]+),\s*=0x([0-9A-Fa-f]{8})$/.exec(rest);
      if (lit) {
        const rd = touchReg(lit[1]);
        const val = parseInt(lit[2], 16);
        if (isGbaIo(val)) {
          constRegs.set(rd, val);
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = 0x${HEX8(val)}u;`] });
        } else if (isGbaRamOrRom(val)) {
          const sym = resolver.resolve(val, { isCall: false });
          constRegs.delete(rd);
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = (uint32_t)(uintptr_t)&${sym.name};`] });
        } else {
          constRegs.set(rd, val);
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = 0x${HEX8(val)}u;`] });
        }
        continue;
      }
      const mem = /^([^,]+),\s*\[([^,\]]+)(?:,\s*([^\]]+))?\]$/.exec(rest);
      if (mem) {
        const rd = touchReg(mem[1]);
        const base = normGbaReg(mem[2]);
        const [type, isSigned] = gbaTypeOfLoad(op);
        constRegs.delete(rd);
        if (base === 'sp') {
          const off = mem[3] ? (parseNum(mem[3]) ?? 0) : 0;
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${slotName(off)};`] });
        } else {
          const rhs = memAccessExpr(base, mem[3], type);
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${isSigned ? `(uint32_t)(int32_t)${rhs}` : rhs};`] });
        }
        continue;
      }
    }
    if (['str', 'strh', 'strb'].includes(op)) {
      const mem = /^([^,]+),\s*\[([^,\]]+)(?:,\s*([^\]]+))?\]$/.exec(rest);
      if (mem) {
        const rs = touchReg(mem[1]);
        const base = normGbaReg(mem[2]);
        const [type] = gbaTypeOfLoad(op);
        if (base === 'sp') {
          const off = mem[3] ? (parseNum(mem[3]) ?? 0) : 0;
          nodes.push({ kind: 'stmt', label, stmts: [`${slotName(off)} = ${rs};`] });
        } else {
          const lhs = memAccessExpr(base, mem[3], type);
          nodes.push({ kind: 'stmt', label, stmts: [`${lhs} = (${type})${rs};`] });
        }
        continue;
      }
    }
    nodes.push({ kind: 'stmt', label, stmts: [`/* ${body} */`] });
  }

  const structured = structureNodes(nodes);
  const usedLabels = collectUsedLabels(structured);
  const regDecls = ['r0', 'r1', 'r2', 'r3', 'r4', 'r5', 'r6', 'r7', 'r8', 'r9', 'r10', 'r11', 'r12']
    .filter(r => usedRegs.has(r) && !['r0', 'r1', 'r2', 'r3'].includes(r));
  const slotDecls = [...stackSlots.keys()].sort();
  const fnName = safeIdent(name, `sub_${HEX8(address ?? parseInt(key, 16))}`);
  const retType = hasReturnValue ? 'uint32_t' : 'uint32_t';

  const out = [
    ...formatMissingHeader(resolver.missingAddresses),
    `/** ${fnName}, 0x${HEX8(address ?? parseInt(key, 16))}: draft lifted from original instructions. */`,
    `${retType} ${fnName}(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {`,
  ];
  if (regDecls.length) out.push(`    uint32_t ${regDecls.map(r => `${r} = 0`).join(', ')};`);
  if (slotDecls.length) out.push(`    uint32_t ${slotDecls.map(s => `${s} = 0`).join(', ')};`);
  out.push(...renderNodes(structured, usedLabels, '    '));
  if (!structured.length || structured.at(-1).kind !== 'return') out.push('    return r0;');
  out.push('}');
  return out.join('\n') + '\n';
}

// ---------------------------------------------------------------------------
// MIPS (PS1, N64, PS2) lifter with branch delay slots
// ---------------------------------------------------------------------------

function normMipsReg(r) {
  const s = r.trim().replace(/^\$/, '').toLowerCase();
  if (s === 'zero' || s === 'r0') return '0';
  return s;
}

const MIPS_LOAD_TYPES = {
  lw: ['uint32_t', false], lh: ['int16_t', true], lhu: ['uint16_t', false],
  lb: ['int8_t', true], lbu: ['uint8_t', false],
  sw: ['uint32_t', false], sh: ['uint16_t', false], sb: ['uint8_t', false],
};

function liftMips({ key, name, address, text, resolver }) {
  const insns = [];
  const targets = new Set();
  for (const raw of text.split(/\r?\n/)) {
    const m = /^([0-9A-F]{8}):\s+[0-9A-F]{8}\s+(.+)$/.exec(raw);
    if (!m) continue;
    const addr = parseInt(m[1], 16);
    const [instPart, notePart = ''] = m[2].split(';');
    const body = instPart.trim();
    const note = notePart.trim();
    if (/^\.word\b/i.test(body)) continue;
    const parts = /^([a-z0-9.]+)\s*(.*)$/i.exec(body);
    if (!parts) continue;
    const op = parts[1].toLowerCase();
    const rest = parts[2].trim();
    if (['beq', 'bne', 'beqz', 'bnez', 'blez', 'bgtz', 'bltz', 'bgez', 'beql', 'bnel', 'blezl', 'bgtzl', 'bltzl', 'bgezl', 'b', 'j'].includes(op)) {
      const tm = /0x([0-9A-Fa-f]{8})\s*$/.exec(rest);
      if (tm) targets.add(parseInt(tm[1], 16));
    }
    insns.push({ addr, op, rest, body, note });
  }

  const usedRegs = new Set();
  const stackSlots = new Map();
  let usedCondTemp = false;
  const touchReg = r => {
    const nr = normMipsReg(r);
    if (nr !== '0' && nr !== 'sp' && nr !== 'ra' && nr !== 'gp') usedRegs.add(nr);
    return nr;
  };
  const slotName = off => {
    const sign = off < 0 ? `n${Math.abs(off).toString(16).toUpperCase()}` : off.toString(16).toUpperCase().padStart(2, '0');
    const nm = `sp_${sign}`;
    stackSlots.set(nm, off);
    return nm;
  };
  const noteAddress = note => {
    const m = /0x([0-9A-Fa-f]{8})/.exec(note);
    return m ? parseInt(m[1], 16) : null;
  };

  const emitSingle = ins => {
    const { op, rest, body, note } = ins;
    if (op === 'nop') return { stmts: [], writes: [] };
    if (op === 'move') {
      const [rd, rs] = rest.split(',').map(touchReg);
      return { stmts: rd === 'sp' || rd === '0' ? [] : [`${rd} = ${rs};`], writes: [rd] };
    }
    if (op === 'li') {
      const [rdRaw, immRaw] = rest.split(',').map(s => s.trim());
      const rd = touchReg(rdRaw);
      const imm = parseNum(immRaw) ?? 0;
      return { stmts: rd === '0' ? [] : [`${rd} = ${fmtImm(imm, { signed: imm < 0, hex: Math.abs(imm) >= 0x100 })};`], writes: [rd] };
    }
    if (op === 'lui') {
      const [rdRaw, immRaw] = rest.split(',').map(s => s.trim());
      const rd = touchReg(rdRaw);
      const imm = parseNum(immRaw) ?? 0;
      return { stmts: [`${rd} = 0x${HEX8((imm << 16) >>> 0)}u;`], writes: [rd] };
    }
    if (['addiu', 'addu', 'add', 'subu', 'sub', 'and', 'andi', 'or', 'ori', 'xor', 'xori', 'nor', 'sll', 'sllv', 'srl', 'srlv', 'sra', 'srav', 'slt', 'slti', 'sltu', 'sltiu'].includes(op)) {
      const args = rest.split(',').map(s => s.trim());
      if (args.length === 3) {
        const rd = touchReg(args[0]);
        if (rd === 'sp' || rd === '0') return { stmts: [], writes: [rd] };
        const rs = touchReg(args[1]);
        const resolved = (op === 'addiu' || op === 'ori') ? noteAddress(note) : null;
        if (resolved !== null && isMipsData(resolved)) {
          const sym = resolver.resolve(resolved, { isCall: false });
          return { stmts: [`${rd} = (uint32_t)(uintptr_t)&${sym.name};`], writes: [rd] };
        }
        // $a0 to $a3 are registers here, where parseNum would read a 6502's hexadecimal numbers
        const imm = args[2].startsWith('$') ? null : parseNum(args[2]);
        const rt = imm !== null ? fmtImm(imm, { signed: imm < 0 && !/i$|^ori$|^andi$|^xori$/.test(op), hex: Math.abs(imm) >= 0x100 }) : touchReg(args[2]);
        let expr;
        if (op === 'addiu' || op === 'addu' || op === 'add') expr = rs === '0' ? rt : `${rs} + ${rt}`;
        else if (op === 'subu' || op === 'sub') expr = rs === '0' ? `-(int32_t)${rt}` : `${rs} - ${rt}`;
        else if (op === 'and' || op === 'andi') expr = `${rs} & ${rt}`;
        else if (op === 'or' || op === 'ori') expr = rs === '0' ? rt : `${rs} | ${rt}`;
        else if (op === 'xor' || op === 'xori') expr = `${rs} ^ ${rt}`;
        else if (op === 'nor') expr = `~(${rs} | ${rt})`;
        else if (op === 'sll' || op === 'sllv') expr = `${rs} << ${rt}`;
        else if (op === 'srl' || op === 'srlv') expr = `${rs} >> ${rt}`;
        else if (op === 'sra' || op === 'srav') expr = `(uint32_t)((int32_t)${rs} >> ${rt})`;
        else if (op === 'slt' || op === 'slti') expr = `(int32_t)${rs} < (int32_t)${rt}`;
        else expr = `${rs} < ${rt}`;
        return { stmts: [`${rd} = ${expr};`], writes: [rd] };
      }
    }
    if (op === 'mult' || op === 'multu') {
      const [a, b] = rest.split(',').map(touchReg);
      usedRegs.add('lo');
      usedRegs.add('hi');
      return {
        stmts: [
          op === 'mult' ? `{ int64_t _p = (int64_t)(int32_t)${a} * (int64_t)(int32_t)${b}; lo = (uint32_t)_p; hi = (uint32_t)((uint64_t)_p >> 32); }`
            : `{ uint64_t _p = (uint64_t)${a} * (uint64_t)${b}; lo = (uint32_t)_p; hi = (uint32_t)(_p >> 32); }`,
        ],
        writes: ['lo', 'hi'],
      };
    }
    if (op === 'mflo' || op === 'mfhi') {
      const rd = touchReg(rest);
      const src = op === 'mflo' ? 'lo' : 'hi';
      usedRegs.add(src);
      return { stmts: [`${rd} = ${src};`], writes: [rd] };
    }
    if (Object.hasOwn(MIPS_LOAD_TYPES, op)) {
      const m = /^([^,]+),\s*(-?(?:0x[0-9a-f]+|\d+))\(([^)]+)\)$/i.exec(rest);
      if (m) {
        const rt = touchReg(m[1]);
        const off = parseNum(m[2]) ?? 0;
        const base = touchReg(m[3]);
        const [type, isSigned] = MIPS_LOAD_TYPES[op];
        const isLoad = op.startsWith('l');
        if (base === 'sp') {
          if (rt === 'ra' || /^s[0-7]$/.test(rt) && !isLoad && off >= 0) return { stmts: [], writes: isLoad ? [rt] : [] };
          const slot = slotName(off);
          return { stmts: [isLoad ? `${rt} = ${slot};` : `${slot} = ${rt};`], writes: isLoad ? [rt] : [] };
        }
        const resolved = noteAddress(note);
        let mem;
        if (resolved !== null && isMipsData(resolved)) {
          const sym = resolver.resolve(resolved, { isCall: false });
          mem = `*(${type} *)(uintptr_t)&${sym.name}`;
        } else if (off === 0) {
          mem = `*(${type} *)(uintptr_t)${base}`;
        } else {
          mem = `*(${type} *)(uintptr_t)(${base} + ${fmtImm(off, { signed: true })})`;
        }
        if (isLoad) {
          return { stmts: [`${rt} = ${isSigned ? `(uint32_t)(int32_t)${mem}` : mem};`], writes: [rt] };
        }
        return { stmts: [`${mem} = (${type})${rt};`], writes: [] };
      }
    }
    return { stmts: [`/* ${body} */`], writes: [] };
  };

  const branchSpec = ins => {
    const { op, rest } = ins;
    const args = rest.split(',').map(s => s.trim());
    const tm = /0x([0-9A-Fa-f]{8})$/.exec(args.at(-1) ?? '');
    const target = tm ? parseInt(tm[1], 16) : null;
    if (op === 'j' || op === 'b') return { kind: 'jump', target, likely: false, reads: [] };
    if (op === 'jal' && target !== null) {
      const sym = resolver.resolve(target, { isCall: true });
      return { kind: 'call', callStmt: `v0 = ${sym.name}(a0, a1, a2, a3);`, reads: [] };
    }
    if (op === 'jr') {
      const r = normMipsReg(args[0]);
      if (r === 'ra') return { kind: 'return', reads: [] };
      touchReg(r);
      return { kind: 'return', callStmt: `((void (*)(void))(uintptr_t)${r})();`, reads: [r] };
    }
    if (op === 'jalr') {
      const r = touchReg(args.at(-1));
      return { kind: 'call', callStmt: `v0 = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)${r})(a0, a1, a2, a3);`, reads: [r] };
    }
    const likely = op.endsWith('l') && op !== 'jal';
    const baseOp = likely ? op.slice(0, -1) : op;
    if (baseOp === 'beq' || baseOp === 'bne') {
      const a = touchReg(args[0]);
      const b = touchReg(args[1]);
      return { kind: 'branch', target, likely, cond: `${a} ${baseOp === 'beq' ? '==' : '!='} ${b}`, reads: [a, b].filter(r => r !== '0') };
    }
    if (['beqz', 'bnez', 'blez', 'bgtz', 'bltz', 'bgez'].includes(baseOp)) {
      const a = touchReg(args[0]);
      const cmp = { beqz: '== 0', bnez: '!= 0', blez: '<= 0', bgtz: '> 0', bltz: '< 0', bgez: '>= 0' }[baseOp];
      const cast = baseOp === 'beqz' || baseOp === 'bnez' ? a : `(int32_t)${a}`;
      return { kind: 'branch', target, likely, cond: `${cast} ${cmp}`, reads: [a].filter(r => r !== '0') };
    }
    return null;
  };

  const nodes = [];
  for (let i = 0; i < insns.length; i++) {
    const ins = insns[i];
    const label = targets.has(ins.addr) ? ins.addr : null;
    const spec = branchSpec(ins);
    if (!spec) {
      nodes.push({ kind: 'stmt', label, stmts: emitSingle(ins).stmts });
      continue;
    }
    // Consume the MIPS delay slot if present and not itself a branch target.
    const next = insns[i + 1];
    const consumeSlot = next && !targets.has(next.addr);
    const slot = consumeSlot ? emitSingle(next) : { stmts: [], writes: [] };
    if (consumeSlot) i++;
    const stmts = [];
    if (spec.kind === 'branch') {
      const clobbers = spec.reads.some(r => slot.writes.includes(r));
      let cond = spec.cond;
      if (spec.likely) {
        stmts.push(`if (${cond}) {`, ...slot.stmts.map(s => `  ${s}`), `  goto L_${HEX8(spec.target)};`, '}');
        nodes.push({ kind: 'stmt', label, stmts });
      } else if (clobbers && slot.stmts.length) {
        usedCondTemp = true;
        stmts.push(`_cond = (${cond});`, ...slot.stmts);
        nodes.push({ kind: 'branch', label, cond: '_cond', target: spec.target, stmts });
      } else {
        stmts.push(...slot.stmts);
        nodes.push({ kind: 'branch', label, cond, target: spec.target, stmts });
      }
    } else if (spec.kind === 'jump') {
      nodes.push({ kind: 'jump', label, target: spec.target, stmts: slot.stmts });
    } else if (spec.kind === 'call') {
      usedRegs.add('v0');
      nodes.push({ kind: 'stmt', label, stmts: [...slot.stmts, spec.callStmt] });
    } else if (spec.kind === 'return') {
      if (spec.callStmt) stmts.push(...slot.stmts, spec.callStmt, 'return v0;');
      else stmts.push(...slot.stmts, 'return v0;');
      nodes.push({ kind: 'return', label, stmts });
    }
  }

  const structured = structureNodes(nodes);
  const usedLabels = collectUsedLabels(structured);
  const argRegs = new Set(['a0', 'a1', 'a2', 'a3']);
  const localRegs = [...usedRegs].filter(r => !argRegs.has(r)).sort();
  const slotDecls = [...stackSlots.keys()].sort();
  const fnName = safeIdent(name, `func_${HEX8(address ?? parseInt(key, 16))}`);

  const out = [
    ...formatMissingHeader(resolver.missingAddresses),
    `/** ${fnName}, 0x${HEX8(address ?? parseInt(key, 16))}: draft lifted from original instructions. */`,
    `uint32_t ${fnName}(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {`,
  ];
  if (localRegs.length) out.push(`    uint32_t ${localRegs.map(r => `${r} = 0`).join(', ')};`);
  if (slotDecls.length) out.push(`    uint32_t ${slotDecls.map(s => `${s} = 0`).join(', ')};`);
  if (usedCondTemp) out.push('    int _cond = 0;');
  out.push(...renderNodes(structured, usedLabels, '    '));
  if (!structured.length || structured.at(-1).kind !== 'return') out.push('    return v0;');
  out.push('}');
  return out.join('\n') + '\n';
}

// ---------------------------------------------------------------------------
// PowerPC (GameCube) lifter (no delay slots)
// ---------------------------------------------------------------------------

function liftPowerPc({ key, name, address, text, resolver }) {
  const insns = [];
  const targets = new Set();
  for (const raw of text.split(/\r?\n/)) {
    const m = /^([0-9A-F]{1,8}):\s+[0-9A-F]{8}\s+(.+)$/.exec(raw);
    if (!m) continue;
    const addr = parseInt(m[1], 16);
    const [instPart, notePart = ''] = m[2].split(';');
    const body = instPart.trim();
    const note = notePart.trim();
    if (/^\.4byte\b/i.test(body)) continue;
    const parts = /^([a-z0-9.]+)\s*(.*)$/i.exec(body);
    if (!parts) continue;
    const op = parts[1].toLowerCase();
    const rest = parts[2].trim();
    if (['b', 'beq', 'bne', 'blt', 'bge', 'bgt', 'ble'].includes(op)) {
      const tm = /0x([0-9A-Fa-f]{1,8})$/.exec(rest);
      if (tm) targets.add(parseInt(tm[1], 16));
    }
    insns.push({ addr, op, rest, body, note });
  }

  const usedRegs = new Set();
  const stackSlots = new Map();
  let lastCmp = null;
  const touchReg = r => {
    const s = r.trim().toLowerCase();
    if (/^r(?:[0-9]|[12][0-9]|3[01])$/.test(s) && s !== 'r1') usedRegs.add(s);
    return s;
  };
  const slotName = off => {
    const nm = `sp_${off < 0 ? `n${Math.abs(off).toString(16).toUpperCase()}` : off.toString(16).toUpperCase().padStart(2, '0')}`;
    stackSlots.set(nm, off);
    return nm;
  };
  const noteAddress = note => {
    const m = /0x([0-9A-Fa-f]{8})/.exec(note);
    return m ? parseInt(m[1], 16) : null;
  };

  const nodes = [];
  for (const { addr, op, rest, body, note } of insns) {
    const label = targets.has(addr) ? addr : null;
    if (op === 'nop' || op === 'mflr' || op === 'mtlr' || op === 'stwu') {
      if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
      continue;
    }
    if (op === 'blr') {
      nodes.push({ kind: 'return', label, stmts: ['return r3;'] });
      continue;
    }
    if (op === 'bl') {
      const tm = /^0x([0-9A-Fa-f]{1,8})$/.exec(rest);
      if (tm) {
        const sym = resolver.resolve(parseInt(tm[1], 16), { isCall: true });
        usedRegs.add('r3');
        nodes.push({ kind: 'stmt', label, stmts: [`r3 = ${sym.name}(r3, r4, r5, r6);`] });
        continue;
      }
    }
    if (op === 'b') {
      const tm = /^0x([0-9A-Fa-f]{1,8})$/.exec(rest);
      if (tm) {
        nodes.push({ kind: 'jump', label, target: parseInt(tm[1], 16), stmts: [] });
        continue;
      }
    }
    if (['beq', 'bne', 'blt', 'bge', 'bgt', 'ble'].includes(op)) {
      const tm = /0x([0-9A-Fa-f]{1,8})$/.exec(rest);
      if (tm) {
        const cmpOp = { beq: '==', bne: '!=', blt: '<', bge: '>=', bgt: '>', ble: '<=' }[op];
        const cond = lastCmp ? `${lastCmp.signed ? `(int32_t)${lastCmp.a}` : lastCmp.a} ${cmpOp} ${lastCmp.signed && !/^-?\d+$/.test(lastCmp.b) ? `(int32_t)${lastCmp.b}` : lastCmp.b}` : `/* ${op} */ 0`;
        nodes.push({ kind: 'branch', label, cond, target: parseInt(tm[1], 16), stmts: [] });
        continue;
      }
    }
    if (op === 'cmpwi' || op === 'cmpw' || op === 'cmplwi' || op === 'cmplw') {
      const args = rest.split(',').map(s => s.trim());
      const a = touchReg(args.at(-2));
      const bNum = parseNum(args.at(-1));
      const b = bNum !== null ? fmtImm(bNum, { signed: bNum < 0 }) : touchReg(args.at(-1));
      lastCmp = { a, b, signed: !op.startsWith('cmpl') };
      if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
      continue;
    }
    if (op === 'li' || op === 'lis') {
      const [rdRaw, immRaw] = rest.split(',').map(s => s.trim());
      const rd = touchReg(rdRaw);
      const imm = parseNum(immRaw) ?? 0;
      const val = op === 'lis' ? ((imm << 16) >>> 0) : imm;
      nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${fmtImm(val, { signed: val < 0, hex: op === 'lis' || Math.abs(val) >= 0x100 })};`] });
      continue;
    }
    if (op === 'mr') {
      const [rd, rs] = rest.split(',').map(touchReg);
      nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${rs};`] });
      continue;
    }
    if (['addi', 'addis', 'add', 'subf', 'mulli', 'mullw', 'ori', 'oris', 'xori', 'andi.', 'slw', 'srw', 'srawi'].includes(op)) {
      const args = rest.split(',').map(s => s.trim());
      if (args.length === 3) {
        const rd = touchReg(args[0]);
        if (rd === 'r1') {
          if (label !== null) nodes.push({ kind: 'stmt', label, stmts: [] });
          continue;
        }
        const resolved = (op === 'addi' || op === 'ori') ? noteAddress(note) : null;
        if (resolved !== null) {
          const sym = resolver.resolve(resolved, { isCall: false });
          nodes.push({ kind: 'stmt', label, stmts: [`${rd} = (uint32_t)(uintptr_t)&${sym.name};`] });
          continue;
        }
        const ra = touchReg(args[1]);
        const bNum = parseNum(args[2]);
        const rb = bNum !== null ? fmtImm(bNum, { signed: bNum < 0, hex: Math.abs(bNum) >= 0x100 }) : touchReg(args[2]);
        let expr;
        if (op === 'addi' || op === 'add') expr = `${ra} + ${rb}`;
        else if (op === 'addis') expr = `${ra} + 0x${HEX8(((bNum ?? 0) << 16) >>> 0)}u`;
        else if (op === 'subf') expr = `${rb} - ${ra}`;
        else if (op === 'mulli' || op === 'mullw') expr = `${ra} * ${rb}`;
        else if (op === 'ori') expr = `${ra} | ${rb}`;
        else if (op === 'oris') expr = `${ra} | 0x${HEX8(((bNum ?? 0) << 16) >>> 0)}u`;
        else if (op === 'xori') expr = `${ra} ^ ${rb}`;
        else if (op === 'andi.') expr = `${ra} & ${rb}`;
        else if (op === 'slw') expr = `${ra} << ${rb}`;
        else if (op === 'srw') expr = `${ra} >> ${rb}`;
        else expr = `(uint32_t)((int32_t)${ra} >> ${rb})`;
        nodes.push({ kind: 'stmt', label, stmts: [`${rd} = ${expr};`] });
        continue;
      }
    }
    if (['lwz', 'lhz', 'lha', 'lbz', 'stw', 'sth', 'stb'].includes(op)) {
      const m = /^([^,]+),\s*(-?(?:0x[0-9a-f]+|\d+))\(([^)]+)\)$/i.exec(rest);
      if (m) {
        const rd = touchReg(m[1]);
        const off = parseNum(m[2]) ?? 0;
        const base = touchReg(m[3]);
        const isLoad = op.startsWith('l');
        const type = { lwz: 'uint32_t', stw: 'uint32_t', lhz: 'uint16_t', sth: 'uint16_t', lha: 'int16_t', lbz: 'uint8_t', stb: 'uint8_t' }[op];
        if (base === 'r1') {
          const slot = slotName(off);
          nodes.push({ kind: 'stmt', label, stmts: [isLoad ? `${rd} = ${slot};` : `${slot} = ${rd};`] });
        } else {
          const resolved = noteAddress(note);
          const mem = resolved !== null
            ? `*(${type} *)(uintptr_t)&${resolver.resolve(resolved, { isCall: false }).name}`
            : off === 0 ? `*(${type} *)(uintptr_t)${base}` : `*(${type} *)(uintptr_t)(${base} + ${fmtImm(off, { signed: true })})`;
          nodes.push({ kind: 'stmt', label, stmts: [isLoad ? `${rd} = ${op === 'lha' ? `(uint32_t)(int32_t)${mem}` : mem};` : `${mem} = (${type})${rd};`] });
        }
        continue;
      }
    }
    nodes.push({ kind: 'stmt', label, stmts: [`/* ${body} */`] });
  }

  const structured = structureNodes(nodes);
  const usedLabels = collectUsedLabels(structured);
  const argRegs = new Set(['r3', 'r4', 'r5', 'r6']);
  const localRegs = [...usedRegs].filter(r => !argRegs.has(r)).sort();
  const slotDecls = [...stackSlots.keys()].sort();
  const fnName = safeIdent(name, `fn_${HEX8(address ?? parseInt(key, 16))}`);

  const out = [
    ...formatMissingHeader(resolver.missingAddresses),
    `/** ${fnName}, 0x${HEX8(address ?? parseInt(key, 16))}: draft lifted from original instructions. */`,
    `uint32_t ${fnName}(uint32_t r3, uint32_t r4, uint32_t r5, uint32_t r6) {`,
  ];
  if (localRegs.length) out.push(`    uint32_t ${localRegs.map(r => `${r} = 0`).join(', ')};`);
  if (slotDecls.length) out.push(`    uint32_t ${slotDecls.map(s => `${s} = 0`).join(', ')};`);
  out.push(...renderNodes(structured, usedLabels, '    '));
  if (!structured.length || structured.at(-1).kind !== 'return') out.push('    return r3;');
  out.push('}');
  return out.join('\n') + '\n';
}

// ---------------------------------------------------------------------------
// 6502 (NES) and 65816 (SNES) lifter
// ---------------------------------------------------------------------------

function lift65xx({ consoleId, key, name, address, text, resolver }) {
  const insns = [];
  const targets = new Set();
  for (const raw of text.split(/\r?\n/)) {
    const m = /^(?:([0-9A-F]{2}):)?([0-9A-F]{4,8}):\s+(?:[0-9A-F]{2}\s+)+\s*([A-Z]{3})(?:\s+([^;]*))?(?:;\s*(.*))?$/.exec(raw.trim());
    if (!m) continue;
    const addr = parseInt(m[2], 16);
    const op = m[3];
    const operand = (m[4] ?? '').trim();
    const note = (m[5] ?? '').trim();
    if (['BEQ', 'BNE', 'BCS', 'BCC', 'BMI', 'BPL', 'JMP'].includes(op)) {
      const tm = /^\$([0-9A-F]{4,6})$/i.exec(operand);
      if (tm) targets.add(parseInt(tm[1], 16));
    }
    insns.push({ addr, op, operand, note });
  }

  let lastCmp = 'a';
  const nodes = [];
  const memRef = operand => {
    const imm = /^#\$([0-9A-F]+)$/i.exec(operand);
    if (imm) return { expr: `0x${imm[1].toUpperCase()}u`, isImm: true };
    const zp = /^\$([0-9A-F]{2,6})$/i.exec(operand);
    if (zp) return { expr: `ram[0x${zp[1].toUpperCase()}u]`, isImm: false };
    const idx = /^\$([0-9A-F]{2,6}),([XY])$/i.exec(operand);
    if (idx) return { expr: `ram[0x${idx[1].toUpperCase()}u + ${idx[2].toLowerCase()}]`, isImm: false };
    return { expr: `/* ${operand} */ 0`, isImm: true };
  };

  for (const { addr, op, operand, note } of insns) {
    const label = targets.has(addr) ? addr : null;
    if (op === 'LDA' || op === 'LDX' || op === 'LDY') {
      const reg = op[2].toLowerCase();
      nodes.push({ kind: 'stmt', label, stmts: [`${reg} = ${memRef(operand).expr};`, `z = (${reg} == 0); n = ((${reg} & 0x80u) != 0);`] });
    } else if (op === 'STA' || op === 'STX' || op === 'STY') {
      const reg = op[2].toLowerCase();
      nodes.push({ kind: 'stmt', label, stmts: [`${memRef(operand).expr} = ${reg};`] });
    } else if (op === 'ADC') {
      nodes.push({ kind: 'stmt', label, stmts: [`{ unsigned _t = a + ${memRef(operand).expr} + c; c = (_t > 0xFFu); a = (uint8_t)_t; z = (a == 0); n = ((a & 0x80u) != 0); }`] });
    } else if (op === 'SBC') {
      nodes.push({ kind: 'stmt', label, stmts: [`{ int _t = (int)a - (int)${memRef(operand).expr} - (1 - c); c = (_t >= 0); a = (uint8_t)_t; z = (a == 0); n = ((a & 0x80u) != 0); }`] });
    } else if (op === 'AND' || op === 'ORA' || op === 'EOR') {
      const sym = { AND: '&', ORA: '|', EOR: '^' }[op];
      nodes.push({ kind: 'stmt', label, stmts: [`a = (uint8_t)(a ${sym} ${memRef(operand).expr});`, 'z = (a == 0); n = ((a & 0x80u) != 0);'] });
    } else if (op === 'ASL' || op === 'LSR' || op === 'ROL' || op === 'ROR') {
      const target = (!operand || operand === 'A') ? 'a' : memRef(operand).expr;
      if (op === 'ASL') nodes.push({ kind: 'stmt', label, stmts: [`c = ((${target} & 0x80u) != 0); ${target} = (uint8_t)(${target} << 1); z = (${target} == 0); n = ((${target} & 0x80u) != 0);`] });
      else if (op === 'LSR') nodes.push({ kind: 'stmt', label, stmts: [`c = (${target} & 1u); ${target} = (uint8_t)(${target} >> 1); z = (${target} == 0); n = 0;`] });
      else if (op === 'ROL') nodes.push({ kind: 'stmt', label, stmts: [`{ unsigned _nc = (${target} & 0x80u) != 0; ${target} = (uint8_t)((${target} << 1) | c); c = _nc; z = (${target} == 0); n = ((${target} & 0x80u) != 0); }`] });
      else nodes.push({ kind: 'stmt', label, stmts: [`{ unsigned _nc = (${target} & 1u); ${target} = (uint8_t)((${target} >> 1) | (c << 7)); c = _nc; z = (${target} == 0); n = ((${target} & 0x80u) != 0); }`] });
    } else if (op === 'INC' || op === 'DEC') {
      const t = memRef(operand).expr;
      nodes.push({ kind: 'stmt', label, stmts: [`${t} = (uint8_t)(${t} ${op === 'INC' ? '+ 1' : '- 1'}); z = (${t} == 0); n = ((${t} & 0x80u) != 0);`] });
    } else if (op === 'INX' || op === 'INY' || op === 'DEX' || op === 'DEY') {
      const r = op[2].toLowerCase();
      nodes.push({ kind: 'stmt', label, stmts: [`${r} = (uint8_t)(${r} ${op[0] === 'I' ? '+ 1' : '- 1'}); z = (${r} == 0); n = ((${r} & 0x80u) != 0);`] });
    } else if (op === 'CMP' || op === 'CPX' || op === 'CPY') {
      lastCmp = op === 'CMP' ? 'a' : op === 'CPX' ? 'x' : 'y';
      const rhs = memRef(operand).expr;
      nodes.push({ kind: 'stmt', label, stmts: [`c = (${lastCmp} >= ${rhs}); z = (${lastCmp} == ${rhs}); n = ((((uint8_t)(${lastCmp} - ${rhs})) & 0x80u) != 0);`] });
    } else if (op === 'BIT') {
      const rhs = memRef(operand).expr;
      nodes.push({ kind: 'stmt', label, stmts: [`z = ((a & ${rhs}) == 0); n = ((${rhs} & 0x80u) != 0);`] });
    } else if (op === 'TAX' || op === 'TAY' || op === 'TXA' || op === 'TYA') {
      const src = op[1].toLowerCase();
      const dst = op[2].toLowerCase();
      nodes.push({ kind: 'stmt', label, stmts: [`${dst} = ${src}; z = (${dst} == 0); n = ((${dst} & 0x80u) != 0);`] });
    } else if (op === 'BEQ' || op === 'BNE' || op === 'BCS' || op === 'BCC' || op === 'BMI' || op === 'BPL') {
      const tm = /^\$([0-9A-F]{4,6})$/i.exec(operand);
      const cond = { BEQ: 'z', BNE: '!z', BCS: 'c', BCC: '!c', BMI: 'n', BPL: '!n' }[op];
      if (tm) nodes.push({ kind: 'branch', label, cond, target: parseInt(tm[1], 16), stmts: [] });
    } else if (op === 'JMP') {
      const tm = /^\$([0-9A-F]{4,6})$/i.exec(operand);
      if (tm && targets.has(parseInt(tm[1], 16))) nodes.push({ kind: 'jump', label, target: parseInt(tm[1], 16), stmts: [] });
      else nodes.push({ kind: 'return', label, stmts: [`/* tail JMP ${operand}${note ? ` ; ${note}` : ''} */`, 'return;'] });
    } else if (op === 'JSR' || op === 'JSL') {
      const tm = /^\$([0-9A-F]{4,6})$/i.exec(operand);
      const callee = tm ? resolver.resolve(parseInt(tm[1], 16), { isCall: true }).name : safeIdent(note.split(/\s+/)[0], 'sub_unknown');
      nodes.push({ kind: 'stmt', label, stmts: [`${callee}();`] });
    } else if (op === 'RTS' || op === 'RTL') {
      nodes.push({ kind: 'return', label, stmts: ['return;'] });
    } else {
      nodes.push({ kind: 'stmt', label, stmts: [`/* ${op}${operand ? ` ${operand}` : ''}${note ? ` ; ${note}` : ''} */`] });
    }
  }

  const structured = structureNodes(nodes);
  const usedLabels = collectUsedLabels(structured);
  const tag = consoleId === 'snes' ? `$${HEX8(address ?? 0).slice(-6)}` : `$${HEX4(address ?? 0)}`;
  const fnName = safeIdent(name, `sub_${key}`);
  const out = [
    ...formatMissingHeader(resolver.missingAddresses),
    `/* dp:contract ${fnName}() */`,
    `/** ${fnName}, ${tag}: draft lifted from original instructions. */`,
    `void ${fnName}(uint8_t *ram) {`,
    '    uint8_t a = 0, x = 0, y = 0;',
    '    unsigned c = 0, z = 0, n = 0;',
    ...renderNodes(structured, usedLabels, '    ', addr => `L_${HEX4(addr)}`),
    '}',
  ];
  return out.join('\n') + '\n';
}

/**
 * Generates a structured C draft from disassembly text produced by `read.mjs`.
 * @param {{ console: string, key: string, name?: string, address?: number, text: string, knownAddresses?: Map<number, string>, knownTwins?: Map<number, string>, codeMapNames?: Map<number, string> }} input
 * @returns {{ code: string, missingAddresses: Record<string, string> }}
 */
export function draftC({
  console: consoleId,
  key,
  name,
  address,
  text,
  knownAddresses = new Map(),
  knownTwins = new Map(),
  codeMapNames = new Map(),
}) {
  const resolver = makeResolver({ consoleId, knownAddresses, knownTwins, codeMapNames });
  let code;
  if (consoleId === 'gba') code = liftGba({ key, name, address, text, resolver });
  else if (consoleId === 'ps1' || consoleId === 'n64' || consoleId === 'ps2') code = liftMips({ key, name, address, text, resolver });
  else if (consoleId === 'gamecube') code = liftPowerPc({ key, name, address, text, resolver });
  else if (consoleId === 'nes' || consoleId === 'snes') code = lift65xx({ consoleId, key, name, address, text, resolver });
  else {
    code = `/** ${safeIdent(name, `sub_${key}`)}: draft lifting is not yet supported for ${consoleId}. */\n`;
  }
  return { code, missingAddresses: resolver.missingAddresses };
}
