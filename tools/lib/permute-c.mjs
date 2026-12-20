// Local semantics-preserving C permuter for `npm run dp -- match --permute`.
// Generates small compiler-sensitive source variations of a differing twin function
// (declaration swaps, commutative flips, relational/if-else inversions, compound
// assignment toggles, subscript/pointer rewrites, and return temporaries) and
// hill-climbs toward an exact byte match. Only a match confirmed by `match` counts.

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
    if (!before || /[=;{}(),+\-*/&|^!<>?:\[]$/.test(before) && !before.endsWith('}')) continue;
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

  // 1. Swap adjacent top-of-block local declarations and split `Type x = expr;`.
  const declRe = /^([ \t]*)((?:const\s+|volatile\s+|unsigned\s+|signed\s+|struct\s+\w+\s+|union\s+\w+\s+|enum\s+\w+\s+)?(?:u8|u16|u32|s8|s16|s32|int|char|short|long|float|double|unsigned|signed|uint8_t|uint16_t|uint32_t|int8_t|int16_t|int32_t|bool|size_t)\b[\s*]*?)([A-Za-z_]\w*)\s*(=\s*([^;]+))?;[ \t]*$/gm;
  const declMatches = [];
  let dm;
  const bodySlice = funcText.slice(bodyStart, bodyClose);
  while ((dm = declRe.exec(bodySlice)) !== null) {
    // Only consider declarations at top brace depth inside the function body.
    const prefix = maskCode(bodySlice.slice(0, dm.index));
    let depth = 0;
    for (const ch of prefix) {
      if (ch === '{') depth++;
      else if (ch === '}') depth--;
    }
    if (depth !== 0) continue;
    const lineStart = bodyStart + dm.index;
    const lineEnd = lineStart + dm[0].length;
    declMatches.push({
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
    }
  }
  for (let i = 0; i + 1 < declMatches.length; i++) {
    const a = declMatches[i];
    const b = declMatches[i + 1];
    // Ensure nothing non-whitespace sits between the two declarations.
    if (funcText.slice(a.end, b.start).trim().length !== 0) continue;
    // Avoid swapping if b's initializer references a.name.
    if (b.init && new RegExp(`\\b${a.name}\\b`).test(b.init)) continue;
    const gap = funcText.slice(a.end, b.start);
    push(funcText.slice(0, a.start) + b.raw + gap + a.raw + funcText.slice(b.end));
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
 * Searches 1-step and greedy 2-step C variations of `functionName` inside `sourceText`
 * using `evaluate(candidateSourceText)` until an exact byte match is found or `maxTries`
 * candidates have been tested.
 */
export async function permuteFunction({
  sourceText,
  functionName,
  baselineScore,
  maxTries = 64,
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

  const firstWave = candidateMutations(span.text, span.returnType);
  const queue = firstWave.map(fn => ({ fn, depth: 1 }));
  for (const fn of firstWave) seen.add(fn);

  while (queue.length && triesUsed < maxTries) {
    const item = queue.shift();
    const candidateSource = replaceFn(item.fn);
    const result = await evaluate(candidateSource);
    triesUsed++;
    const score = scoreMatch(result);
    if (result?.same) {
      return { matched: true, improved: true, sourceText: candidateSource, triesUsed, best: result };
    }
    if (score < bestScore) {
      bestScore = score;
      bestFn = item.fn;
      bestSource = candidateSource;
      bestResult = result;
      if (item.depth < 2) {
        const nextWave = candidateMutations(bestFn, span.returnType);
        for (const nextFn of nextWave) {
          if (!seen.has(nextFn)) {
            seen.add(nextFn);
            queue.unshift({ fn: nextFn, depth: item.depth + 1 });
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
