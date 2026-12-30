// SN Systems' builds of GCC for the PlayStation 2, for `match` on a game its studio built with ProDG (#1624): GCC 2.95.2
// and 2.95.3 as SN ported them, which save a function's registers with `sq` where Sony's own EE-GCC (gcc.mjs) uses `sd`.
// They are programs for Windows, fetched to the contributor's computer from decompme/compilers' release, each checked
// against its hash, and never in the repository.
//
// What they are: GCC, so under the GPL. That release publishes no source and names no licence for them; SN's own files
// in its ProDG packages, COPYING, GnuSrc.txt and GnuSrcPS2.txt, say its product contains software under the GNU General
// Public License, ported or modified, with source on request from SN Systems, and list the programs the GPL covers.
// Only programs on that list are kept here: the driver, cpp, cc1, cc1plus and as, the GNU assembler. ps2eeas, SN's own
// assembler, which each package also holds, isn't on it, and is left out as the package is unpacked; the driver runs
// the GNU one.
//
// They run through wibo (decompals/wibo, MIT), which runs 32-bit Windows command-line programs, fetched the same way:
// on Linux as it is, and on a Mac its build for Intel's chip, which a Mac with Apple's chip runs through Rosetta 2,
// Apple's own translator, when the person has installed it (`softwareupdate --install-rosetta`, which setup asks
// before running). Windows runs them as they are, with no wibo. A build is kept only once it compiles a file of the
// tools' own to the object it's known to make, so a wibo or a computer that runs it differently is found out at once.

import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { arch, platform } from 'node:os';
import { dirname, join } from 'node:path';
import { gunzipSync } from 'node:zlib';
import { LOCAL } from '../lib/paths.mjs';
import { makeOnce } from '../lib/shared.mjs';
import { fetchChecked } from '../lib/download.mjs';
import { filesIn } from '../lib/binaryen.mjs';

const RELEASE = 'https://github.com/decompme/compilers/releases/download/compilers';
// the programs SN's own list puts under the GPL, and the driver's settings, which is all that's kept of a package
const KEPT = /(^|\/)(ee-gcc\.exe|cpp\.exe|cc1\.exe|cc1plus\.exe|as\.exe|specs)$/;
// a file of the tools' own, compiled as a build is checked: a switch, a float, a 64-bit sum and registers to save
const SELFTEST = `extern int ext(int);
struct pair { int a, b; };
int pick(int x) { switch (x) { case 0: return ext(1); case 1: return 7; case 2: return ext(3) + 2; case 3: return 9; case 4: return ext(x); default: return -1; } }
float scale(float x) { return x * 2.5f + 1.0f; }
long wide(long a, long b) { return a + b + ext((int)a); }
int three(int a, int b, int c) { int x = ext(a), y = ext(b); return x + y + ext(c); }
void copy(struct pair *to, const struct pair *from) { *to = *from; }
`;
/** The builds the tools fetch: where, its hash, and the object each makes of the tools' own file at -O2 -G0. */
export const SN_GCC = {
  '2.95.2-273a': { url: `${RELEASE}/ee-gcc2.95.2-273a.tar.gz`, sha256: 'ee9d9a7fccb59aebfa78a5587f6f8059660b91f705acddbc292ad2243c8e562e', selftest: '45866a9b2d12254ad33800218fae01280837d939e24db38141eacc38d47678c4' },
  '2.95.3-114': { url: `${RELEASE}/ee-gcc2.95.3-114.tar.gz`, sha256: 'dbc2c8c764631788d4cbb4c848c3cb0002fded0f4a95bae39e6d8b794391a6cb', selftest: '45866a9b2d12254ad33800218fae01280837d939e24db38141eacc38d47678c4' },
  '2.95.3-136': { url: `${RELEASE}/ee-gcc2.95.3-136.tar.gz`, sha256: '3b6ae6897229ad005aaf1b0afaa1f3cb46e74b4c21a42e01130c07c0c598067f', selftest: '5fdc036785a9cce3b3722b2aded6a78f21d3d57eefa1a816efd7d5b60cc2176f' },
};
const WIBO_RELEASE = 'https://github.com/decompals/wibo/releases/download/1.2.0';
/** wibo 1.2.0, by the computer it runs on. */
export const WIBO = {
  'linux-x64': { url: `${WIBO_RELEASE}/wibo-x86_64`, sha256: '13f86a2d618f0dbe67179d349625345eabf9b46450295cb4c904e49f6aff85af' },
  'darwin-x64': { url: `${WIBO_RELEASE}/wibo-macos`, sha256: '2b3000ef6a7a490c24ccd71967735ae0005e218922e51806cca1b8d77fd3cf7c' },
  'darwin-arm64': { url: `${WIBO_RELEASE}/wibo-macos`, sha256: '2b3000ef6a7a490c24ccd71967735ae0005e218922e51806cca1b8d77fd3cf7c', rosetta: true },
};
// every folder of work on this computer has the compilers from here (../lib/workspace.mjs)
const FOLDER = join(LOCAL, 'ps2', 'sn-gcc');

/** Whether a Mac with Apple's chip has Rosetta 2, which runs wibo's build for Intel's chip. */
export const hasRosetta = () => spawnSync('arch', ['-x86_64', '/usr/bin/true']).status === 0;

/** wibo, fetched if this computer hasn't it yet: where it is, or null on Windows, which runs its own programs. */
export async function ensureWibo(log = console.log) {
  if (platform() === 'win32') return null;
  const known = WIBO[`${platform()}-${arch()}`];
  if (!known) throw new Error(`SN Systems' compilers are programs for Windows, which wibo runs on Linux on Intel's or AMD's chip and on a Mac, and not on ${platform()} ${arch()}: on Windows, the tools run in WSL.`);
  if (known.rosetta && !hasRosetta()) throw new Error('SN Systems\' compilers run through wibo, which a Mac with Apple\'s chip runs through Rosetta 2, Apple\'s own translator, and this Mac hasn\'t it yet: softwareupdate --install-rosetta installs it, from Apple.');
  const file = join(FOLDER, `wibo-${known.sha256.slice(0, 12)}`);
  return makeOnce(FOLDER, () => (existsSync(file) ? file : null), async () => {
    log('Getting wibo 1.2.0, which runs the compiler\'s programs for Windows (decompals/wibo, MIT)…');
    writeFileSync(`${file}.part`, await fetchChecked(known.url, known.sha256, 'wibo 1.2.0'), { mode: 0o755 });
    renameSync(`${file}.part`, file);
  }, { doing: 'getting wibo' });
}

// runs the driver of a build in `cwd`, its temporary files in `temporary`: through wibo, or by itself on Windows
function drive(wibo, folder, args, cwd, temporary) {
  const driver = join(folder, 'bin', 'ee-gcc.exe');
  const result = spawnSync(wibo ?? driver, [...(wibo ? [driver] : []), ...args], { cwd, env: { ...process.env, LC_ALL: 'C', TMP: temporary, TEMP: temporary, TMPDIR: temporary }, encoding: 'utf8', timeout: 120000 });
  return { ok: !result.error && result.status === 0, said: `${result.stdout ?? ''}${result.stderr ?? ''}`.replace(/\r/g, '').trim() || result.error?.message || '' };
}

/** The object a build makes of the tools' own file, by its SHA-256: what a kept build is checked against. */
export function selftestOf(wibo, folder) {
  const work = join(FOLDER, `test-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    writeFileSync(join(work, 'selftest.c'), SELFTEST);
    const built = drive(wibo, folder, ['-O2', '-G0', '-c', 'selftest.c', '-o', 'selftest.o'], work, work);
    if (!built.ok || !existsSync(join(work, 'selftest.o'))) throw new Error(`SN Systems' compiler didn't run ${wibo ? 'through wibo ' : ''}on this computer: ${built.said.split('\n')[0] || 'it made nothing'}`);
    return createHash('sha256').update(readFileSync(join(work, 'selftest.o'))).digest('hex');
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
}

/**
 * SN Systems' GCC `version` and wibo, fetched if this computer hasn't them yet and checked: { wibo, folder }.
 */
export async function ensureSnGcc(version, log = console.log) {
  const known = SN_GCC[version];
  if (!known) throw new Error(`The tools fetch SN Systems' GCC ${Object.keys(SN_GCC).join(', ')}, and not ${version}.`);
  const wibo = await ensureWibo(log), folder = join(FOLDER, `${version}-${known.sha256.slice(0, 12)}`);
  return makeOnce(FOLDER, () => (existsSync(join(folder, 'checked')) ? { wibo, folder } : null), () => fetchBuild(version, known, wibo, folder, log), { doing: `getting SN Systems' GCC ${version}` });
}

async function fetchBuild(version, known, wibo, folder, log) {
  log(`Getting SN Systems' GCC ${version} for the PlayStation 2, from decompme/compilers' release…`);
  const files = filesIn(gunzipSync(await fetchChecked(known.url, known.sha256, `SN Systems' GCC ${version}`)));
  const making = `${folder}.making-${process.pid}`;
  rmSync(making, { recursive: true, force: true });
  try {
    for (const [name, bytes] of files) {
      const path = name.replace(/^\.\//, '');
      if (!KEPT.test(path)) continue;
      if (path.startsWith('/') || path.includes('\\') || path.split('/').some(part => !part || part === '.' || part === '..')) {
        throw new Error(`SN Systems' GCC archive has an unsafe entry path: ${path}`);
      }
      mkdirSync(dirname(join(making, path)), { recursive: true });
      writeFileSync(join(making, path), bytes);
    }
    const made = selftestOf(wibo, making);
    if (known.selftest && made !== known.selftest) throw new Error(`SN Systems' GCC ${version} doesn't make the object it's known to make of the tools' own file on this computer, so it isn't kept.`);
    writeFileSync(join(making, 'checked'), `${made}\n`);
    rmSync(folder, { recursive: true, force: true });
    renameSync(making, folder);
  } finally {
    rmSync(making, { recursive: true, force: true });
  }
}

/**
 * Compiles a file with SN Systems' GCC `version`, as its driver does, `args` its flags and the file, in `cwd`:
 * { ok, said }, what it said. Temporary files go in `temporary`.
 */
export async function runSnGcc(version, args, { cwd, temporary, log = console.log }) {
  const { wibo, folder } = await ensureSnGcc(version, log);
  return drive(wibo, folder, args, cwd, temporary);
}

/**
 * How SN's own assembler puts a constant of 64 bits in a register, a list of steps, each { op, by }, or null for one
 * the GNU assembler of its package is left to write. Worked out from The Sims, whose own code writes 100 of its 122
 * long constants just so; the rest are the ones left alone here or in code of another compiler's (#2826). A constant
 * whose top 16 bits are all ones starts with a LUI, as far up as its 32 bits with their sign still say it, and any
 * other with its highest 16 bits from the first one set. The rest follows 16 bits at a time, each from the next one
 * set, and a last shift for the zeros left.
 */
export function longConstant(value) {
  const v = BigInt.asUintN(64, value), signed = BigInt.asIntN(64, value);
  const under = n => (1n << BigInt(n)) - 1n, from = bits => Math.max(bits.toString(2).length - 16, 0);
  // what 32 bits say, and a run of ones by itself, which is a small number and a shift or two
  if (v <= under(32) || (signed < 0n && signed >= -0x80000000n)) return null;
  if ((v >> 63n === 0n && ((v + (v & -v)) & v) === 0n) || v === under(64) - under(32)) return null;
  const steps = [];
  let at, rest;
  if (v >> 48n === under(16)) {
    at = 1;
    while (signed >> BigInt(at) < -0x80000000n) at++;
    steps.push({ op: 'lui', by: Number(v >> BigInt(at + 16) & under(16)) });
    rest = v & under(at + 16);
  } else {
    at = from(v);
    steps.push({ op: 'li', by: Number(v >> BigInt(at)) });
    rest = v & under(at);
  }
  while (rest) {
    const next = from(rest);
    if (at > next) steps.push({ op: 'dsll', by: at - next });
    steps.push({ op: 'ori', by: Number(rest >> BigInt(next)) });
    rest &= under(next);
    at = next;
  }
  if (at) steps.push({ op: 'dsll', by: at });
  return steps;
}

/**
 * The 32 bits of the floating point number a `li.s` line gives, as GCC writes it, decimal, sometimes with an exponent:
 * exact decimal rounding to the nearest float, to the even one halfway, with no double rounding through a JS number.
 * Null for what isn't a number.
 */
export function floatBits(text) {
  const parsed = /^([+-]?)(?:(\d+)(?:\.(\d*))?|\.(\d+))(?:[eE]([+-]?\d+))?$/.exec(text);
  if (!parsed) return null;
  const negative = parsed[1] === '-';
  const whole = parsed[2] ?? '', fraction = parsed[3] ?? parsed[4] ?? '';
  const digits = (whole + fraction).replace(/^0+/, '');
  const power = Number(parsed[5] ?? 0) - fraction.length;
  if (!Number.isFinite(power)) return power > 0 ? (negative ? 0xFF800000 : 0x7F800000) : (negative ? 0x80000000 : 0);
  if (!digits) return negative ? 0x80000000 : 0;
  const magnitude = digits.length + power - 1;
  if (magnitude > 40) return negative ? 0xFF800000 : 0x7F800000;
  if (magnitude < -50) return negative ? 0x80000000 : 0;
  const ten = BigInt(digits);
  const num = power >= 0 ? ten * 10n ** BigInt(power) : ten;
  const den = power >= 0 ? 1n : 10n ** BigInt(-power);
  // the exact power of two at or under the number
  let e = num.toString(2).length - den.toString(2).length;
  if (e >= 0 ? num < (den << BigInt(e)) : (num << BigInt(-e)) < den) e--;
  if (e > 127) return negative ? 0xFF800000 : 0x7F800000;
  // the number in units of an ulp, rounded to the nearest whole one, the even one halfway
  const scale = e >= -126 ? 23 - e : 149;
  const a = scale >= 0 ? num << BigInt(scale) : num;
  const b = scale >= 0 ? den : den << BigInt(-scale);
  const q = a / b, r = a % b;
  let m = r * 2n > b || (r * 2n === b && (q & 1n) === 1n) ? q + 1n : q;
  let bits;
  if (e >= -126) {
    if (m === 1n << 24n) {
      m >>= 1n;
      e++;
    }
    if (e > 127) return negative ? 0xFF800000 : 0x7F800000;
    bits = ((e + 127) << 23) | Number(m - (1n << 23n));
  } else bits = m >= 1n << 23n ? 0x00800000 : Number(m);
  return (negative ? bits | 0x80000000 : bits) >>> 0;
}

/**
 * The compiler's assembly with each constant it leaves to the assembler, a `dli` or a float's `li.s`, written as SN's
 * own would: a float as `lui $at` with its top 16 bits when there are any, `ori $at` with the bottom 16 when there are
 * any, then `mtc1 $at`, or one `mtc1 $zero` for zero. The GNU assembler at -G8 puts a float in `.lit4` instead,
 * reached through $gp, which is not what the original has (#2944).
 */
export const asSn = assembly => assembly.replace(/^([ \t]*)dli[ \t]+(\$\w+),[ \t]*(-?)(0x[0-9a-f]+|\d+)\b[^\n]*$/gim, (line, indent, register, minus, digits) => {
  const value = BigInt(digits);
  if (value >> 64n) return line;
  const steps = longConstant(minus ? -value : value);
  if (!steps) return line;
  return steps.map(({ op, by }) => `${indent}${op}\t${register},${op === 'lui' || op === 'li' ? '' : `${register},`}${by}`).join('\n');
}).replace(/^([ \t]*)li\.s[ \t]+(\$f\d+),[ \t]*([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)(?=[ \t\r#]|$)[^\n]*$/gim, (line, indent, register, value) => {
  const bits = floatBits(value);
  if (bits === null) return line;
  if (bits === 0) return `${indent}mtc1\t$zero,${register}`;
  const high = bits >>> 16, low = bits & 0xFFFF, out = [];
  if (high) out.push(`${indent}lui\t$at,${high}`);
  if (low) out.push(`${indent}ori\t$at,${high ? '$at' : '$zero'},${low}`);
  out.push(`${indent}mtc1\t$at,${register}`);
  return out.join('\n');
});
