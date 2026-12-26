// The helpers a twin relies on (#2760): the functions its code reaches that are the twin of none of the original's, so
// no proof of their own says they're right. A twin's proof is of them too, and its mark holds their code
// (proofs.mjs, marksIn). A function that's a twin has its own proof, and what it calls is that one's to answer for.
//
// They're found from the names in the code, as the C is written: a call, a pointer to a function, and what a macro or
// a table of the game's stands for, one after another. A name that's a file's own, static, is that file's, and any
// other is of whichever file of the version defines it. A name after a . or a -> is a struct's member, and no function.
// So a helper only one of the builds uses, MATCHING's or the Dreamport's, counts in both: it asks for a proof again
// sooner than it has to, and never later. The kit's own functions aren't the version's, and aren't looked at.

const NAMES = /(?<![\w.]|->)[A-Za-z_]\w*/g;
const namesIn = text => new Set(text.match(NAMES) ?? []);

const noQuotes = text => text.replace(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'/g, found => ' '.repeat(found.length));

// a piece that's no line outside a function but the rest of one, left there as piecesIn works no #if out: a function
// that opens a brace once and closes it in both ways of an #if ends, for it, at the first of the two
function isLeftOver({ text, pre }) {
  if (pre) return false;
  if (/^(?:if|else|while|for|do|switch|return|goto|case)\b/.test(text)) return true;
  let depth = 0;
  for (const c of noQuotes(text)) {
    if (c === '{') depth++;
    else if (c === '}' && --depth < 0) return true;
  }
  return depth !== 0;
}

// what a line outside every function defines that names of functions can be in, a macro or each value given where it's
// defined, a pointer to a function among them, as { name, text, own }: none for a declaration, nor for an enum, whose
// names are numbers
function valuesOf({ text, pre }) {
  if (pre) {
    const macro = /^#\s*define\s+([A-Za-z_]\w*)([\s\S]*)$/.exec(text);
    return macro ? [{ name: macro[1], text: macro[2], own: true }] : [];
  }
  if (!text.includes('=') || /^(?:typedef\s+)?enum\b[^;={]*\{/.test(text)) return [];
  const own = /^(?:\w+\s+)*?static\b/.test(text), values = [];
  // each name the line defines is up to a comma outside every bracket, and its value after an = outside them too
  const bare = noQuotes(text);
  for (let i = 0, from = 0, at = -1, depth = 0; i <= bare.length; i++) {
    const c = bare[i];
    if (c === '(' || c === '[' || c === '{') depth++;
    else if (c === ')' || c === ']' || c === '}') depth--;
    else if (c === '=' && !depth && at < 0) at = i;
    else if (i === bare.length || (c === ',' && !depth)) {
      const before = at < 0 ? '' : bare.slice(from, at).replace(/__attribute__\s*\(\(.*?\)\)/g, '');
      const name = /\(\s*\*+\s*(?:(?:const|volatile)\s+)*([A-Za-z_]\w*)/.exec(before) ?? /([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*$/.exec(before);
      if (name) values.push({ name: name[1], text: text.slice(at + 1, i), own });
      from = i + 1;
      at = -1;
    }
  }
  return values;
}

/**
 * What finds the helpers a twin relies on, from `files`, each { file, pieces, headers }: a file of C, what it holds as
 * piecesIn gives it (../gba/match.mjs), and the pieces of each of the game's own headers it includes. `isTwin(file,
 * name)` says whether a function is the twin of one of the original's. Gives `reached(file, name, text)`: the helpers
 * and the values that `text`, the code of the twin `name` in `file`, reaches, each { file, name, code }, `code` null
 * for a value or a header's own function, in the order of their files and names.
 */
export function helpersOf(files, isTwin) {
  const inFile = new Map(), anywhere = new Map(), leftOver = new Map();
  for (const { file, pieces, headers } of files) {
    const own = new Map();
    inFile.set(file, own);
    const add = (found, header = false) => {
      // a file's own line comes before one of its headers' of the same name, and both count
      own.set(found.name, [...own.get(found.name) ?? [], found]);
      if (!found.own && !header) anywhere.set(found.name, [...anywhere.get(found.name) ?? [], found]);
    };
    const values = (rest, header) => {
      for (const value of rest.flatMap(valuesOf)) add({ ...value, file, code: null }, header);
    };
    // which function what's left over is of isn't said, so it counts as code of each of the file's
    const left = pieces.rest.some(isLeftOver) ? pieces.rest.filter(piece => !piece.pre).map(piece => piece.text).join('\n') : '';
    leftOver.set(file, left);
    for (const f of pieces.functions) add({ name: f.name, file, text: `${f.code}\n${left}`, code: f.code, own: f.own, twin: isTwin(file, f.name) });
    values(pieces.rest.filter(piece => !left || piece.pre || /^(?:static|const|extern)\b/.test(piece.text)), false);
    // a header's own functions are in the mark of every file that includes it, and what they call is looked at here
    for (const header of headers) {
      for (const f of header.functions) add({ name: f.name, file, text: f.code, code: null, own: true }, true);
      values(header.rest, true);
    }
  }
  return (from, name, text) => {
    const found = new Set(), queue = [{ file: from, text: `${text}\n${leftOver.get(from) ?? ''}` }];
    while (queue.length) {
      const { file, text: code } = queue.pop();
      for (const word of namesIn(code)) {
        for (const each of inFile.get(file)?.get(word) ?? anywhere.get(word) ?? []) {
          if (each.twin || found.has(each) || (each.file === from && each.name === name)) continue;
          found.add(each);
          queue.push(each);
        }
      }
    }
    const order = each => `${each.file.replaceAll('\\', '/')}\n${each.name}\n${each.code ?? ''}`;
    return [...found].sort((a, b) => (order(a) < order(b) ? -1 : order(a) > order(b) ? 1 : 0));
  };
}
