// Local semantics-preserving C permuter for `npm run dp -- match --permute`.
// Generates small compiler-sensitive source variations of a differing twin function
// (declaration swaps/splits/merges including typedef locals at any block depth,
// commutative flips, relational/if-else/boolean inversions, masks, compound
// assignment toggles, subscript/pointer rewrites, and return temporaries) and
// searches in bounded hardware-adaptive parallel batches toward an exact byte match.
// Only a match confirmed by `match` counts.

import { hardwareJobs } from './at-once.mjs';

// Lex `text` replacing comments and string/char literals with same-length spaces
// while keeping exact character indices aligned with `text`.
function maskCode(text) {
  let out = '';
  for (let i = 0; i < text.length;) {
    const two = text.slice(i, i + 2);
    if (two === '//') {
      const end = text.indexOf('\n', i);
      const stop = end < 0 ? text.length : end;
      out += text.slice(i, stop).replace(/[^\n]/g, ' ');
      i = stop;
    } else if (two === '/*') {
      const end = text.indexOf('*/', i + 2);
      const stop = end < 0 ? text.length : end + 2;
      out += text.slice(i, stop).replace(/[^\n]/g, ' ');
      i = stop;
    } else if (text[i] === '"' || text[i] === '\'') {
      const quote = text[i];
      let end = i + 1;
      while (end < text.length && text[end] !== quote && text[end] !== '\n') {
        if (text[end] === '\\') end++;
        end++;
      }
      end = Math.min(text.length, end + 1);
      out += ' '.repeat(end - i);
      i = end;
    } else {
      out += text[i++];
    }
  }
  return out;
}

/**
 * Finds the exact character span of `functionName`'s definition in `sourceText`:
 * `{ start, end, bodyStart, bodyEnd, returnType, text }`, or null when absent.
 */
export function extractFunctionSpan(sourceText, functionName) {
  const masked = maskCode(sourceText);
  const re = new RegExp(`\\b${functionName.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}\\s*\\(`, 'g');
  let m;
  while ((m = re.exec(masked)) !== null) {
    // Reject calls inside expressions by checking what precedes the identifier.
    const before = masked.slice(0, m.index).trimEnd();
    // A `*` before it is a pointer given back: a product's call has no body after it, which is looked for below.
    if (!before || /[=;{}(),+\-/&|^!<>?:\[]$/.test(before) && !before.endsWith('}')) continue;
    // Match closing paren of parameter list.
    const parenOpen = masked.indexOf('(', m.index);
    let depth = 0;
    let p = parenOpen;
    for (; p < masked.length; p++) {
      if (masked[p] === '(') depth++;
      else if (masked[p] === ')') {
        depth--;
        if (depth === 0) break;
      }
    }
    if (depth !== 0) continue;
    let bodyStart = p + 1;
    while (bodyStart < masked.length && /\s/.test(masked[bodyStart])) bodyStart++;
    if (masked[bodyStart] !== '{') continue;
    // Match closing brace of function body.
    let brace = 0;
    let q = bodyStart;
    for (; q < masked.length; q++) {
      if (masked[q] === '{') brace++;
      else if (masked[q] === '}') {
        brace--;
        if (brace === 0) break;
      }
    }
    if (brace !== 0) continue;
    // Walk back to start of return-type / qualifiers line.
    let sigStart = m.index;
    while (sigStart > 0 && !/[;{}]/.test(masked[sigStart - 1])) sigStart--;
    while (sigStart < m.index && /\s/.test(sourceText[sigStart])) sigStart++;
    const returnType = masked.slice(sigStart, m.index).replace(/\b(?:static|inline|extern|__inline__)\b/g, '').trim();
    return {
      start: sigStart,
      end: q + 1,
      bodyStart,
      bodyEnd: q,
      returnType,
      text: sourceText.slice(sigStart, q + 1),
    };
  }
  return null;
}

const isPureSideEffectFree = expr => !/[()=]|(\+\+|--)/.test(expr) && expr.trim().length > 0;

function hasTopLevelCall(text) {
  return /[()=]|(\+\+|--)/.test(text);
}

function findMatchingBrace(masked, openIdx) {
  let depth = 0;
  for (let i = openIdx; i < masked.length; i++) {
    if (masked[i] === '{') depth++;
    else if (masked[i] === '}') {
      depth--;
      if (depth === 0) return i;
    }
  }
  return -1;
}

function findMatchingParen(masked, openIdx) {
  let depth = 0;
  for (let i = openIdx; i < masked.length; i++) {
    if (masked[i] === '(') depth++;
    else if (masked[i] === ')') {
      depth--;
      if (depth === 0) return i;
    }
  }
  return -1;
}

function splitTopLevelBinary(expr, ops) {
  let paren = 0;
  let bracket = 0;
  for (let i = 0; i < expr.length; i++) {
    const ch = expr[i];
    if (ch === '(') paren++;
    else if (ch === ')') paren--;
    else if (ch === '[') bracket++;
    else if (ch === ']') bracket--;
    if (paren !== 0 || bracket !== 0) continue;
    for (const op of ops) {
      if (expr.startsWith(op, i)) {
        const prev = expr[i - 1] ?? '';
        const next = expr[i + op.length] ?? '';
        // Guard against matching single '&'/'|' inside '&&'/'||', '+' inside '++', '=' inside '==' or '!='.
        if (op === '+' && (prev === '+' || next === '+' || next === '=')) continue;
        if (op === '&' && (prev === '&' || next === '&' || next === '=')) continue;
        if (op === '|' && (prev === '|' || next === '|' || next === '=')) continue;
        if (op === '^' && next === '=') continue;
        if ((op === '<' || op === '>') && (next === '=' || prev === op || next === op || prev === '-')) continue;
        const left = expr.slice(0, i).trim();
        const right = expr.slice(i + op.length).trim();
        if (left && right) return { op, left, right, at: i };
      }
    }
  }
  return null;
}

/**
 * Generates deterministic single-step semantics-preserving C variations of a function.
 * @param {string} funcText
 * @param {string} [returnType]
 * @returns {string[]}
 */
export function candidateMutations(funcText, returnType = '') {
  const out = [];
  const seen = new Set([funcText]);
  const push = next => {
    if (next && next !== funcText && !seen.has(next)) {
      seen.add(next);
      out.push(next);
    }
  };

  const masked = maskCode(funcText);
  const bodyOpen = masked.indexOf('{');
  const bodyClose = bodyOpen >= 0 ? findMatchingBrace(masked, bodyOpen) : -1;
  if (bodyOpen < 0 || bodyClose < 0) return out;
  const bodyStart = bodyOpen + 1;

  // 1. Local declarations (built-in and custom typedef types) at any brace depth:
  //    adjacent swaps, independent moves to start/end of a consecutive declaration run,
  //    split `Type x = expr;` -> `Type x; x = expr;`, and merge `Type x; x = expr;` -> `Type x = expr;`.
  const NON_TYPE_KEYWORDS = new Set(['return', 'goto', 'case', 'else', 'sizeof', 'typeof', 'switch', 'while', 'for', 'if', 'do', 'break', 'continue', 'default']);
  const declRe = /^([ \t]*)((?:const\s+|volatile\s+|register\s+|unsigned\s+|signed\s+|struct\s+\w+\s+|union\s+\w+\s+|enum\s+\w+\s+)*[A-Za-z_]\w*(?:\s+(?:unsigned|signed|short|long|int|char|const|volatile))*\s*\*?\s*\*?\s*)([A-Za-z_]\w*)\s*(=\s*([^;]+))?;[ \t]*$/gm;
  const declMatches = [];
  let dm;
  const bodySlice = funcText.slice(bodyStart, bodyClose);
  while ((dm = declRe.exec(bodySlice)) !== null) {
    const rawType = dm[2].trim();
    const firstWord = rawType.split(/\s+/)[0].replace(/\*+$/, '');
    if (NON_TYPE_KEYWORDS.has(firstWord) || NON_TYPE_KEYWORDS.has(dm[3])) continue;
    // Reject plain assignments or labels misread as declarations: require either `*`, a struct/union/enum/const/volatile/register/unsigned/signed prefix,
    // a built-in scalar type, or a type token followed by whitespace (not `=`).
    if (!/\s|\*/.test(dm[2])) continue;
    const prefix = maskCode(bodySlice.slice(0, dm.index));
    let depth = 0;
    for (const ch of prefix) {
      if (ch === '{') depth++;
      else if (ch === '}') depth--;
    }
    const lineStart = bodyStart + dm.index;
    const lineEnd = lineStart + dm[0].length;
    if (masked.slice(lineStart, lineEnd).trim().length === 0) continue;
    // Skip lines that look like `foo bar` macro calls only if preceded by `case` / `label:` on same line.
    if (/^\s*case\b/.test(dm[0])) continue;
    declMatches.push({
      depth,
      start: lineStart,
      end: lineEnd,
      indent: dm[1],
      type: dm[2],
      name: dm[3],
      init: dm[5]?.trim() ?? null,
      raw: dm[0],
    });
    if (dm[5]) {
      const splitText = `${dm[1]}${dm[2]}${dm[3]};\n${dm[1]}${dm[3]} = ${dm[5].trim()};`;
      push(funcText.slice(0, lineStart) + splitText + funcText.slice(lineEnd));
    } else {
      // Try merging `Type x;\n x = expr;` -> `Type x = expr;`.
      const after = funcText.slice(lineEnd);
      const mergeRe = new RegExp(`^([ \\t]*\\r?\\n[ \\t]*)${dm[3].replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}\\s*=\\s*([^;]+);`);
      const mm = mergeRe.exec(after);
      if (mm) {
        const merged = `${dm[1]}${dm[2]}${dm[3]} = ${mm[2].trim()};`;
        push(funcText.slice(0, lineStart) + merged + after.slice(mm[0].length));
      }
    }
  }
  const refsName = (text, name) => new RegExp(`\\b${name.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}\\b`).test(text);
  const independent = (a, b) => !(b.init && refsName(b.init, a.name)) && !(a.init && refsName(a.init, b.name));
  // Group contiguous declaration runs at the same brace depth.
  for (let runStart = 0; runStart < declMatches.length;) {
    let runEnd = runStart + 1;
    while (
      runEnd < declMatches.length &&
      declMatches[runEnd].depth === declMatches[runStart].depth &&
      funcText.slice(declMatches[runEnd - 1].end, declMatches[runEnd].start).trim().length === 0
    ) {
      runEnd++;
    }
    const run = declMatches.slice(runStart, runEnd);
    for (let i = 0; i + 1 < run.length; i++) {
      const a = run[i], b = run[i + 1];
      if (!independent(a, b)) continue;
      const gap = funcText.slice(a.end, b.start);
      push(funcText.slice(0, a.start) + b.raw + gap + a.raw + funcText.slice(b.end));
    }
    if (run.length >= 3) {
      const spanStart = run[0].start;
      const spanEnd = run.at(-1).end;
      const lines = run.map(d => d.raw);
      for (let i = 1; i < run.length; i++) {
        // Move run[i] to front if independent of all earlier items.
        if (run.slice(0, i).every(prev => independent(prev, run[i]))) {
          const moved = [lines[i], ...lines.slice(0, i), ...lines.slice(i + 1)].join('\n');
          push(funcText.slice(0, spanStart) + moved + funcText.slice(spanEnd));
        }
      }
      for (let i = 0; i < run.length - 1; i++) {
        // Move run[i] to end if independent of all later items.
        if (run.slice(i + 1).every(next => independent(run[i], next))) {
          const moved = [...lines.slice(0, i), ...lines.slice(i + 1), lines[i]].join('\n');
          push(funcText.slice(0, spanStart) + moved + funcText.slice(spanEnd));
        }
      }
    }
    runStart = runEnd;
  }

  // 2. Invert `if (cond) { A } else { B }` -> `if (!(cond)) { B } else { A }`.
  const ifRe = /\bif\s*\(/g;
  let im;
  while ((im = ifRe.exec(masked)) !== null) {
    const pOpen = masked.indexOf('(', im.index);
    const pClose = findMatchingParen(masked, pOpen);
    if (pClose < 0) continue;
    let aStart = pClose + 1;
    while (aStart < masked.length && /\s/.test(masked[aStart])) aStart++;
    if (masked[aStart] !== '{') continue;
    const aEnd = findMatchingBrace(masked, aStart);
    if (aEnd < 0) continue;
    let afterA = aEnd + 1;
    while (afterA < masked.length && /\s/.test(masked[afterA])) afterA++;
    if (!masked.startsWith('else', afterA) || /\w/.test(masked[afterA + 4] ?? '')) continue;
    let bStart = afterA + 4;
    while (bStart < masked.length && /\s/.test(masked[bStart])) bStart++;
    if (masked[bStart] !== '{') continue;
    const bEnd = findMatchingBrace(masked, bStart);
    if (bEnd < 0) continue;
    const cond = funcText.slice(pOpen + 1, pClose).trim();
    const blockA = funcText.slice(aStart, aEnd + 1);
    const blockB = funcText.slice(bStart, bEnd + 1);
    const negated = `!(${cond})`;
    push(funcText.slice(0, im.index) + `if (${negated}) ${blockB} else ${blockA}` + funcText.slice(bEnd + 1));
  }

  // 3. Commutative operand swaps and relational operator inversions in parens/assignments.
  const swapRegionRe = /(\([^();{}]{3,80}\)|=\s*[^;{}]{3,80}(?=;))/g;
  let sm;
  while ((sm = swapRegionRe.exec(masked)) !== null) {
    const whole = funcText.slice(sm.index, sm.index + sm[0].length);
    const isParen = whole.startsWith('(');
    const inner = isParen ? whole.slice(1, -1) : whole.slice(1);
    const lead = isParen ? '(' : '= ';
    const trail = isParen ? ')' : '';
    const comm = splitTopLevelBinary(inner.trim(), ['==', '!=', '+', '&', '|', '^']);
    if (comm && !hasTopLevelCall(comm.left) && !hasTopLevelCall(comm.right) && isPureSideEffectFree(comm.left) && isPureSideEffectFree(comm.right)) {
      push(funcText.slice(0, sm.index) + `${lead}${comm.right} ${comm.op} ${comm.left}${trail}` + funcText.slice(sm.index + sm[0].length));
    }
    const rel = splitTopLevelBinary(inner.trim(), ['<=', '>=', '<', '>']);
    if (rel && !hasTopLevelCall(rel.left) && !hasTopLevelCall(rel.right) && isPureSideEffectFree(rel.left) && isPureSideEffectFree(rel.right)) {
      const flip = { '<=': '>=', '>=': '<=', '<': '>', '>': '<' }[rel.op];
      push(funcText.slice(0, sm.index) + `${lead}${rel.right} ${flip} ${rel.left}${trail}` + funcText.slice(sm.index + sm[0].length));
    }
  }

  // 4. Compound assignment toggles (`x += y;` <-> `x = x + y;`).
  const compToExp = /([A-Za-z_][\w.>-]*)\s*(\+|-|\||&|\^)=\s*([^;]+);/g;
  let cm;
  while ((cm = compToExp.exec(funcText)) !== null) {
    if (cm.index < bodyStart || cm.index >= bodyClose) continue;
    const [full, lhs, op, rhs] = cm;
    if (masked.slice(cm.index, cm.index + full.length).trim().length === 0) continue;
    if (hasTopLevelCall(lhs)) continue;
    push(funcText.slice(0, cm.index) + `${lhs} = ${lhs} ${op} (${rhs.trim()});` + funcText.slice(cm.index + full.length));
  }
  const expToComp = /([A-Za-z_][\w.>-]*)\s*=\s*\1\s*(\+|-|\||&|\^)\s*([^;]+);/g;
  let em;
  while ((em = expToComp.exec(funcText)) !== null) {
    if (em.index < bodyStart || em.index >= bodyClose) continue;
    const [full, lhs, op, rhs] = em;
    if (masked.slice(em.index, em.index + full.length).trim().length === 0) continue;
    if (hasTopLevelCall(lhs) || /\|\||&&/.test(rhs)) continue;
    push(funcText.slice(0, em.index) + `${lhs} ${op}= ${rhs.trim()};` + funcText.slice(em.index + full.length));
  }

  // 5. Array subscript <-> pointer dereference (`base[idx]` <-> `*(base + idx)`).
  const subRe = /\b([A-Za-z_]\w*)\[([^[\];()]+)\]/g;
  let am;
  while ((am = subRe.exec(funcText)) !== null) {
    if (am.index < bodyStart || am.index >= bodyClose) continue;
    if (masked.slice(am.index, am.index + am[0].length).trim().length === 0) continue;
    const prev = funcText.slice(Math.max(0, am.index - 20), am.index);
    if (/\b(?:u8|u16|u32|s8|s16|s32|int|char|short|long|float|double|uint\d+_t|int\d+_t)\s+$/.test(prev)) continue;
    push(funcText.slice(0, am.index) + `*(${am[1]} + ${am[2].trim()})` + funcText.slice(am.index + am[0].length));
  }
  const ptrRe = /\*\(\s*([A-Za-z_]\w*)\s*\+\s*([^();]+?)\s*\)/g;
  let pm;
  while ((pm = ptrRe.exec(funcText)) !== null) {
    if (pm.index < bodyStart || pm.index >= bodyClose) continue;
    if (masked.slice(pm.index, pm.index + pm[0].length).trim().length === 0) continue;
    push(funcText.slice(0, pm.index) + `${pm[1]}[${pm[2].trim()}]` + funcText.slice(pm.index + pm[0].length));
  }

  // 6. `for` header post-increment <-> pre-increment (`i++` <-> `++i`).
  const forIncRe = /(for\s*\([^;]*;[^;]*;\s*)([A-Za-z_]\w*)\+\+(\s*\))/g;
  let fm;
  while ((fm = forIncRe.exec(funcText)) !== null) {
    push(funcText.slice(0, fm.index) + `${fm[1]}++${fm[2]}${fm[3]}` + funcText.slice(fm.index + fm[0].length));
  }
  const forPreRe = /(for\s*\([^;]*;[^;]*;\s*)\+\+([A-Za-z_]\w*)(\s*\))/g;
  while ((fm = forPreRe.exec(funcText)) !== null) {
    push(funcText.slice(0, fm.index) + `${fm[1]}${fm[2]}++${fm[3]}` + funcText.slice(fm.index + fm[0].length));
  }

  // 7. Return temporary (`return expr;` -> `{ <retType> _dp_ret = expr; return _dp_ret; }`).
  const cleanRet = returnType.trim();
  if (cleanRet && cleanRet !== 'void' && !/[{}]/.test(cleanRet)) {
    const retRe = /\breturn\s+([^;]+);/g;
    let rm;
    while ((rm = retRe.exec(funcText)) !== null) {
      if (rm.index < bodyStart || rm.index >= bodyClose) continue;
      if (masked.slice(rm.index, rm.index + rm[0].length).trim().length === 0) continue;
      const expr = rm[1].trim();
      if (/^[A-Za-z_]\w*$/.test(expr) || /^\d+$/.test(expr)) continue;
      push(funcText.slice(0, rm.index) + `{ ${cleanRet} _dp_ret = ${expr}; return _dp_ret; }` + funcText.slice(rm.index + rm[0].length));
    }
  }

  // 8. Boolean zero-check forms (`if (!x)` <-> `if (x == 0)`, `if (x)` <-> `if (x != 0)`).
  const pureRef = '[A-Za-z_][\\w.>-]*';
  for (const [re, to] of [
    [new RegExp(`\\bif\\s*\\(\\s*!(${pureRef})\\s*\\)`, 'g'), m => `if (${m[1]} == 0)`],
    [new RegExp(`\\bif\\s*\\(\\s*(${pureRef})\\s*==\\s*0\\s*\\)`, 'g'), m => `if (!${m[1]})`],
    [new RegExp(`\\bif\\s*\\(\\s*(${pureRef})\\s*\\)`, 'g'), m => `if (${m[1]} != 0)`],
    [new RegExp(`\\bif\\s*\\(\\s*(${pureRef})\\s*!=\\s*0\\s*\\)`, 'g'), m => `if (${m[1]})`],
  ]) {
    let bm;
    while ((bm = re.exec(funcText)) !== null) {
      if (bm.index < bodyStart || bm.index >= bodyClose) continue;
      if (masked.slice(bm.index, bm.index + bm[0].length).trim().length === 0) continue;
      push(funcText.slice(0, bm.index) + to(bm) + funcText.slice(bm.index + bm[0].length));
    }
  }

  // 9. Narrow cast <-> bitmask (`(u8)(x)` <-> `((x) & 0xFF)`, `(u16)(x)` <-> `((x) & 0xFFFF)`).
  const castToMask = /\(\s*(u8|u16|uint8_t|uint16_t)\s*\)\s*\(([^();]+)\)/g;
  let km;
  while ((km = castToMask.exec(funcText)) !== null) {
    if (km.index < bodyStart || km.index >= bodyClose) continue;
    if (masked.slice(km.index, km.index + km[0].length).trim().length === 0) continue;
    const expr = km[2].trim();
    if (!isPureSideEffectFree(expr)) continue;
    const mask = /8/.test(km[1]) ? '0xFF' : '0xFFFF';
    push(funcText.slice(0, km.index) + `((${expr}) & ${mask})` + funcText.slice(km.index + km[0].length));
  }
  const maskToCast = /\(\s*\(([^();]+)\)\s*&\s*(0x[fF]{2}|0x[fF]{4}|255|65535)\s*\)/g;
  while ((km = maskToCast.exec(funcText)) !== null) {
    if (km.index < bodyStart || km.index >= bodyClose) continue;
    if (masked.slice(km.index, km.index + km[0].length).trim().length === 0) continue;
    const expr = km[1].trim();
    if (!isPureSideEffectFree(expr)) continue;
    const cast = /f{4}|65535/i.test(km[2]) ? 'u16' : 'u8';
    push(funcText.slice(0, km.index) + `(${cast})(${expr})` + funcText.slice(km.index + km[0].length));
  }

  return out;
}

export function scoreMatch(result) {
  if (!result || result.error) return Number.POSITIVE_INFINITY;
  if (result.same) return -1e9;
  const differing = result.differing ?? 1e6;
  const longer = Math.abs(result.longer ?? 0);
  const first = Math.max(0, result.first ?? 0);
  return differing * 10000 + longer * 100 - first;
}

/**
 * Searches multi-step C variations of `functionName` inside `sourceText` using
 * `evaluate(candidateSourceText, evalId)` in bounded hardware-adaptive parallel batches,
 * allowing limited equal-score plateaus at depth 1 so two-step register swaps are found.
 */
export async function permuteFunction({
  sourceText,
  functionName,
  baselineScore,
  maxTries = 96,
  maxDepth = 4,
  concurrency = null,
  evaluate,
}) {
  const span = extractFunctionSpan(sourceText, functionName);
  if (!span) {
    return { matched: false, improved: false, sourceText, triesUsed: 0, best: null };
  }
  const replaceFn = newFn => sourceText.slice(0, span.start) + newFn + sourceText.slice(span.end);
  const seen = new Set([span.text]);
  let bestFn = span.text;
  let bestSource = sourceText;
  let bestScore = baselineScore;
  let bestResult = null;
  let triesUsed = 0;
  let evalSeq = 0;
  let plateauExpanded = 0;

  const firstWave = candidateMutations(span.text, span.returnType);
  const queue = firstWave.map(fn => ({ fn, depth: 1 }));
  for (const fn of firstWave) seen.add(fn);

  while (queue.length && triesUsed < maxTries) {
    const remaining = maxTries - triesUsed;
    const batchSize = concurrency
      ? Math.max(1, Math.min(concurrency, remaining, queue.length))
      : hardwareJobs({ wanted: Math.min(queue.length, remaining), max: 6, bytesEach: 120 * 1024 * 1024 });
    const batch = queue.splice(0, batchSize);
    const evaluated = await Promise.all(batch.map(async item => {
      const id = evalSeq++;
      const candidateSource = replaceFn(item.fn);
      const result = await evaluate(candidateSource, id);
      return { item, candidateSource, result, score: scoreMatch(result) };
    }));
    triesUsed += evaluated.length;

    const hit = evaluated.find(e => e.result?.same);
    if (hit) {
      return { matched: true, improved: true, sourceText: hit.candidateSource, triesUsed, best: hit.result };
    }

    for (const entry of evaluated) {
      const { item, candidateSource, result, score } = entry;
      if (score < bestScore) {
        bestScore = score;
        bestFn = item.fn;
        bestSource = candidateSource;
        bestResult = result;
        if (item.depth < maxDepth) {
          const nextWave = candidateMutations(bestFn, span.returnType);
          for (const nextFn of nextWave.reverse()) {
            if (!seen.has(nextFn)) {
              seen.add(nextFn);
              queue.unshift({ fn: nextFn, depth: item.depth + 1 });
            }
          }
        }
      } else if (item.depth === 1 && score === bestScore && Number.isFinite(score) && plateauExpanded < 4) {
        plateauExpanded++;
        const nextWave = candidateMutations(item.fn, span.returnType);
        for (const nextFn of nextWave) {
          if (!seen.has(nextFn)) {
            seen.add(nextFn);
            queue.push({ fn: nextFn, depth: item.depth + 1 });
          }
        }
      }
    }
  }

  return {
    matched: false,
    improved: bestScore < baselineScore,
    sourceText: bestSource,
    triesUsed,
    best: bestResult,
  };
}
