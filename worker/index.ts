// The site's Worker. Cloudflare serves the built site's files by themselves, the games under /play/
// included; this runs only for the addresses wrangler.jsonc sends it: the accounts API under /api/,
// players' public profiles under /players/ (docs/ACCOUNTS.md), and /report/, which sends a launcher's
// report (docs/REPORTS.md).

import { ACHIEVEMENT_PATTERN, GAME_PATTERN, MINIMUM_AGE, NAME_PATTERN, achievementsDataOf, isWay, type Way } from '../src/lib/players';
import { Cancelled, WayError, accountOf, b64url, signInPage, type Flight, type WayEnv } from './ways';
import { KEPT_DAYS, MOST_PACKED, MOST_SAVES_PACKED, readReport, savesUnpack } from '../kit/gba/report.js';

interface Env extends WayEnv {
  ASSETS: Fetcher;
  // the accounts' database; without it, as in a copy of the site with no database, the API says so
  DB?: D1Database;
  // players' reports (docs/REPORTS.md): Turnstile's public key for the widget and its secret, which keep scripts
  // out, and the key the owner's tools read the reports with. REPORTS_UNCHECKED is for a copy run on a computer
  TURNSTILE_SITEKEY?: string;
  TURNSTILE_SECRET?: string;
  REPORTS_KEY?: string;
  REPORTS_UNCHECKED?: string;
}

// the cookies: only this site's own pages over HTTPS get them, and no script can read them. The
// session; an account that's new here, while its player picks a name; and a sign-in on its way
// through a service's own page.
const SESSION = '__Host-dreamports';
const NEWCOMER = '__Host-dreamports-new';
const FLIGHT = '__Host-dreamports-oauth';
const DAY = 86_400_000;
const SESSION_DAYS = 365;
const NEWCOMER_MS = 30 * 60_000;
const FLIGHT_MS = 10 * 60_000;
const APP_TOKEN_PREFIX = 'dpa_';
const APP_TOKEN_MAX = 20;
const APP_LABEL_MAX = 60;
const APP_LOOPBACK_MS = 60_000;
const APP_DEVICE_MS = 10 * 60_000;
const APP_DEVICE_POLL_S = 5;
const APP_CODE_PATTERN = /^[A-Za-z0-9_-]{43}$/;
const APP_TOKEN_PATTERN = /^dpa_[A-Za-z0-9_-]{43}$/;
const APP_ID_PATTERN = /^[A-Za-z0-9_-]{16,32}$/;
const PKCE_STATE_PATTERN = /^[A-Za-z0-9_-]{16,64}$/;
const PKCE_CHALLENGE_PATTERN = /^[A-Za-z0-9_-]{43}$/;
const PKCE_VERIFIER_PATTERN = /^[A-Za-z0-9._~-]{43,128}$/;
const DEVICE_CODE_ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
const DEVICE_USER_CODE_PATTERN = /^[ABCDEFGHJKLMNPQRSTUVWXYZ23456789]{8}$/;
// a game can't have kept an achievement before this, or after now
const FIRST_DAY = Date.UTC(2026, 0, 1);
const MOST_PER_GAME = 500;
// players' reports: how many one sender may send in an hour and in a day, how many the site takes in a day, how much
// it keeps in all; how long it keeps one is the kit's KEPT_DAYS
const REPORTS_AN_HOUR = 5;
const REPORTS_A_DAY = 20;
const REPORTS_A_DAY_IN_ALL = 200;
const REPORTS_BYTES_IN_ALL = 500_000_000;
const HOUR = 3_600_000;

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname.startsWith('/api/oauth/')) return oauth(request, env, url);
    if (url.pathname.startsWith('/api/')) return api(request, env, url);
    if (url.pathname.startsWith('/players/')) return playerPage(request, env, url);
    if (url.pathname === '/report/' && request.method === 'POST') return reportPage(request, env, url);
    return env.ASSETS.fetch(request);
  },
} satisfies ExportedHandler<Env>;

// ---------- Responses ----------

class Problem extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

function json(data: unknown, status = 200, cookies: string[] = []) {
  const headers = new Headers({
    'Content-Type': 'application/json; charset=utf-8',
    'Cache-Control': 'no-store',
    'X-Content-Type-Options': 'nosniff',
  });
  for (const cookie of cookies) headers.append('Set-Cookie', cookie);
  return new Response(JSON.stringify(data), { status, headers });
}

async function readTextLimited(request: Request, maxBytes: number, tooBig: string): Promise<string> {
  const declared = request.headers.get('Content-Length');
  if (declared !== null) {
    const length = Number(declared);
    if (Number.isFinite(length) && length > maxBytes) throw new Problem(413, tooBig);
  }
  if (!request.body) return '';
  const reader = request.body.getReader();
  const chunks: Uint8Array[] = [];
  let total = 0;
  try {
    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      total += value.byteLength;
      if (total > maxBytes) {
        await reader.cancel().catch(() => {});
        throw new Problem(413, tooBig);
      }
      chunks.push(value);
    }
  } finally {
    reader.releaseLock();
  }
  const bytes = new Uint8Array(total);
  let offset = 0;
  for (const chunk of chunks) {
    bytes.set(chunk, offset);
    offset += chunk.byteLength;
  }
  return new TextDecoder().decode(bytes);
}

async function readBody(request: Request): Promise<Record<string, unknown>> {
  const text = await readTextLimited(request, 32_768, 'That’s too much at once.');
  try {
    const body = text ? JSON.parse(text) : {};
    if (body && typeof body === 'object' && !Array.isArray(body)) return body;
  } catch {}
  throw new Problem(400, 'The request wasn’t readable.');
}

async function timingSafeEqualText(a: string, b: string): Promise<boolean> {
  const encoder = new TextEncoder();
  const [da, db] = await Promise.all([
    crypto.subtle.digest('SHA-256', encoder.encode(a)),
    crypto.subtle.digest('SHA-256', encoder.encode(b)),
  ]);
  const subtle = crypto.subtle as SubtleCrypto & { timingSafeEqual?: (x: BufferSource, y: BufferSource) => boolean };
  if (typeof subtle.timingSafeEqual === 'function') return subtle.timingSafeEqual(da, db);
  const va = new Uint8Array(da);
  const vb = new Uint8Array(db);
  let diff = 0;
  for (let i = 0; i < va.length; i++) diff |= va[i] ^ vb[i];
  return diff === 0;
}

const cookie = (name: string, value: string, ms: number) =>
  `${name}=${value}; Path=/; Max-Age=${Math.floor(ms / 1000)}; Secure; HttpOnly; SameSite=Lax`;
const ended = (name: string) => cookie(name, '', 0);

function cookieValue(request: Request, name: string, pattern = /^[A-Za-z0-9_-]{43}$/) {
  for (const part of (request.headers.get('Cookie') ?? '').split(';')) {
    const [key, value] = part.trim().split('=');
    if (key === name && value && pattern.test(value)) return value;
  }
  return null;
}

// ---------- The database ----------

// The tables, made the first time each copy of the Worker uses the database. Times are milliseconds
// since 1970, and ids are base64url.
const SCHEMA = [
  `CREATE TABLE IF NOT EXISTS players (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    name_key TEXT NOT NULL UNIQUE,
    public INTEGER NOT NULL DEFAULT 0,
    created INTEGER NOT NULL
  )`,
  // an account a player signs in with: the service, and the account's id there. One per service.
  `CREATE TABLE IF NOT EXISTS ways (
    way TEXT NOT NULL,
    account TEXT NOT NULL,
    player TEXT NOT NULL REFERENCES players (id) ON DELETE CASCADE,
    created INTEGER NOT NULL,
    used INTEGER,
    PRIMARY KEY (way, account),
    UNIQUE (player, way)
  ) WITHOUT ROWID`,
  // a session is kept by the SHA-256 of its cookie's value, never the value itself
  `CREATE TABLE IF NOT EXISTS sessions (
    hash TEXT PRIMARY KEY,
    player TEXT NOT NULL REFERENCES players (id) ON DELETE CASCADE,
    created INTEGER NOT NULL,
    expires INTEGER NOT NULL
  )`,
  `CREATE INDEX IF NOT EXISTS sessions_player ON sessions (player)`,
  `CREATE INDEX IF NOT EXISTS sessions_expires ON sessions (expires)`,
  // an account that's new here, for half an hour while its player picks a name, kept by the SHA-256
  // of its cookie's value
  `CREATE TABLE IF NOT EXISTS newcomers (
    hash TEXT PRIMARY KEY,
    way TEXT NOT NULL,
    account TEXT NOT NULL,
    expires INTEGER NOT NULL
  )`,
  `CREATE TABLE IF NOT EXISTS achievements (
    player TEXT NOT NULL REFERENCES players (id) ON DELETE CASCADE,
    game TEXT NOT NULL,
    id TEXT NOT NULL,
    earned INTEGER NOT NULL,
    PRIMARY KEY (player, game, id)
  ) WITHOUT ROWID`,
  // an app sign-in token: kept by the SHA-256 of its bearer value, scoped to achievements only
  `CREATE TABLE IF NOT EXISTS app_tokens (
    id TEXT PRIMARY KEY,
    hash TEXT NOT NULL UNIQUE,
    player TEXT NOT NULL REFERENCES players (id) ON DELETE CASCADE,
    label TEXT NOT NULL,
    created INTEGER NOT NULL,
    used INTEGER,
    expires INTEGER NOT NULL
  )`,
  `CREATE INDEX IF NOT EXISTS app_tokens_player ON app_tokens (player)`,
  `CREATE INDEX IF NOT EXISTS app_tokens_expires ON app_tokens (expires)`,
  // short-lived sign-in grants for browser loopback PKCE codes and browserless device codes
  `CREATE TABLE IF NOT EXISTS app_grants (
    hash TEXT PRIMARY KEY,
    kind TEXT NOT NULL,
    user_code_hash TEXT,
    player TEXT REFERENCES players (id) ON DELETE CASCADE,
    label TEXT NOT NULL,
    challenge TEXT,
    state TEXT,
    port INTEGER,
    status TEXT NOT NULL,
    created INTEGER NOT NULL,
    expires INTEGER NOT NULL,
    polled INTEGER NOT NULL DEFAULT 0
  )`,
  `CREATE INDEX IF NOT EXISTS app_grants_user_code ON app_grants (user_code_hash)`,
  `CREATE INDEX IF NOT EXISTS app_grants_expires ON app_grants (expires)`,
  // a player's report: the presses of their visit, packed, and the reason they chose. The sender is the SHA-256 of
  // their address with the day and a secret, so no address is kept and one sender can't be followed past a day; the
  // hash is of what was sent, so the same report twice is kept once
  `CREATE TABLE IF NOT EXISTS reports (
    id TEXT PRIMARY KEY,
    created INTEGER NOT NULL,
    sender TEXT NOT NULL,
    hash TEXT NOT NULL UNIQUE,
    game TEXT NOT NULL,
    reason TEXT NOT NULL,
    start TEXT NOT NULL,
    kept_save INTEGER NOT NULL,
    frames INTEGER NOT NULL,
    buttons TEXT NOT NULL,
    held TEXT NOT NULL,
    bytes INTEGER NOT NULL
  )`,
  // the save memory a report's game began from, packed, by the key the browser keeps it under: a table of its own,
  // as most reports have none. A report's bytes count its saves too
  `CREATE TABLE IF NOT EXISTS report_saves (
    report TEXT NOT NULL,
    key TEXT NOT NULL,
    packed TEXT NOT NULL,
    PRIMARY KEY (report, key)
  ) WITHOUT ROWID`,
  `CREATE INDEX IF NOT EXISTS reports_created ON reports (created)`,
  `CREATE INDEX IF NOT EXISTS reports_sender ON reports (sender, created)`,
];

let schema: Promise<unknown> | null = null;
function ready(db: D1Database) {
  schema ??= db.batch(SCHEMA.map((sql) => db.prepare(sql))).catch((error) => {
    schema = null;
    throw error;
  });
  return schema;
}

const random = (bytes: number) => b64url(crypto.getRandomValues(new Uint8Array(bytes)));
const hashOf = async (token: string) => b64url(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(token)));

interface Player {
  id: string;
  name: string;
  public: number;
  created: number;
}

async function signedIn(db: D1Database, request: Request): Promise<Player | null> {
  const token = cookieValue(request, SESSION);
  if (!token) return null;
  return db
    .prepare(
      'SELECT p.id, p.name, p.public, p.created FROM sessions s JOIN players p ON p.id = s.player WHERE s.hash = ? AND s.expires > ?',
    )
    .bind(await hashOf(token), Date.now())
    .first<Player>();
}

interface AppSession {
  id: string;
  player: string;
  name: string;
  label: string;
}

// an app bearer token: valid only for achievement sync and signing that app out
async function signedInApp(db: D1Database, request: Request): Promise<AppSession | null> {
  const header = request.headers.get('Authorization') ?? '';
  const match = /^Bearer\s+(\S+)$/.exec(header.trim());
  if (!match || !APP_TOKEN_PATTERN.test(match[1])) return null;
  const now = Date.now();
  const row = await db
    .prepare(
      'SELECT t.id, t.player, t.label, p.name FROM app_tokens t JOIN players p ON p.id = t.player WHERE t.hash = ? AND t.expires > ?',
    )
    .bind(await hashOf(match[1]), now)
    .first<AppSession>();
  if (!row) return null;
  await db.prepare('UPDATE app_tokens SET used = ? WHERE id = ?').bind(now, row.id).run();
  return row;
}

function cleanAppLabel(raw: unknown): string {
  if (typeof raw !== 'string') return 'Dreamports app';
  const cleaned = raw.replace(/[\u0000-\u001f\u007f-\u009f]+/g, ' ').replace(/\s+/g, ' ').trim().slice(0, APP_LABEL_MAX);
  return cleaned || 'Dreamports app';
}

function validLoopbackPort(port: unknown): number | null {
  if (typeof port !== 'number' || !Number.isInteger(port) || port < 1024 || port > 65535) return null;
  return port;
}

function normalizeUserCode(raw: unknown): string | null {
  if (typeof raw !== 'string') return null;
  const clean = raw.replace(/[\s-]+/g, '').toUpperCase();
  return DEVICE_USER_CODE_PATTERN.test(clean) ? clean : null;
}

function generateUserCode(): string {
  const bytes = crypto.getRandomValues(new Uint8Array(8));
  let code = '';
  for (let i = 0; i < 8; i++) code += DEVICE_CODE_ALPHABET[bytes[i] & 31];
  return code;
}

async function ensureAppTokenRoom(db: D1Database, playerId: string, now: number) {
  await db.batch([
    db.prepare('DELETE FROM app_tokens WHERE expires <= ?').bind(now),
    db.prepare('DELETE FROM app_grants WHERE expires <= ?').bind(now),
  ]);
  const count = await db.prepare('SELECT COUNT(*) AS n FROM app_tokens WHERE player = ? AND expires > ?').bind(playerId, now).first<number>('n');
  if ((count ?? 0) >= APP_TOKEN_MAX) {
    throw new Problem(400, `You already have ${APP_TOKEN_MAX} signed-in apps. Take one away on your profile first.`);
  }
}

async function mintAppToken(db: D1Database, playerId: string, label: string, now: number) {
  await ensureAppTokenRoom(db, playerId, now);
  const token = `${APP_TOKEN_PREFIX}${random(32)}`;
  const id = random(12);
  const expires = now + SESSION_DAYS * DAY;
  await db
    .prepare('INSERT INTO app_tokens (id, hash, player, label, created, used, expires) VALUES (?, ?, ?, ?, ?, NULL, ?)')
    .bind(id, await hashOf(token), playerId, label, now, expires)
    .run();
  return { id, token, expires };
}

async function saveAchievementsForGame(
  db: D1Database,
  env: Env,
  url: URL,
  playerId: string,
  game: string,
  given: unknown,
): Promise<{ saved: number; earned: Record<string, number> }> {
  const known = GAME_PATTERN.test(game) ? await knownAchievementsOf(env, url, game) : null;
  if (!known) throw new Problem(400, 'That game doesn’t keep achievements here.');
  if (!given || typeof given !== 'object' || Array.isArray(given)) throw new Problem(400, 'No achievements were sent.');
  const entries = Object.entries(given);
  if (entries.length > MOST_PER_GAME) throw new Problem(400, 'That’s more achievements than the game has.');
  const now = Date.now();
  const earned: Record<string, number> = Object.create(null);
  for (const [id, at] of entries) {
    if (!ACHIEVEMENT_PATTERN.test(id) || !known.has(id)) continue;
    earned[id] = typeof at === 'number' && at >= FIRST_DAY && at <= now ? Math.floor(at) : now;
  }
  const onProfile = async () => (await earnedBy(db, playerId))[game] ?? {};
  if (!Object.keys(earned).length) return { saved: 0, earned: await onProfile() };
  const sent = JSON.stringify(earned);
  const total = await db
    .prepare(
      `SELECT (SELECT COUNT(*) FROM achievements WHERE player = ?1 AND game = ?2)
            + (SELECT COUNT(*) FROM json_each(?3) WHERE key NOT IN (SELECT id FROM achievements WHERE player = ?1 AND game = ?2)) AS n`,
    )
    .bind(playerId, game, sent)
    .first<number>('n');
  if ((total ?? 0) > MOST_PER_GAME) throw new Problem(400, 'That’s more achievements than the game has.');
  const result = await db
    .prepare(
      `INSERT INTO achievements (player, game, id, earned)
       SELECT ?, ?, key, value FROM json_each(?) WHERE true
       ON CONFLICT (player, game, id) DO UPDATE SET earned = excluded.earned WHERE excluded.earned < achievements.earned`,
    )
    .bind(playerId, game, sent)
    .run();
  return { saved: result.meta.changes ?? 0, earned: await onProfile() };
}

// a new session: the statements that keep it, and the cookie that carries it. Signing in again ends
// the session this browser had.
async function newSession(db: D1Database, request: Request, player: string) {
  const token = random(32);
  const now = Date.now();
  const statements = [
    db.prepare('INSERT INTO sessions (hash, player, created, expires) VALUES (?, ?, ?, ?)').bind(await hashOf(token), player, now, now + SESSION_DAYS * DAY),
    db.prepare('DELETE FROM sessions WHERE expires <= ?').bind(now),
  ];
  const old = cookieValue(request, SESSION);
  if (old) statements.push(db.prepare('DELETE FROM sessions WHERE hash = ?').bind(await hashOf(old)));
  return { statements, cookie: cookie(SESSION, token, SESSION_DAYS * DAY) };
}

// the account that's new here, from this browser's cookie, while it lasts
async function newcomer(db: D1Database, request: Request) {
  const token = cookieValue(request, NEWCOMER);
  if (!token) return null;
  const hash = await hashOf(token);
  const row = await db.prepare('SELECT way, account FROM newcomers WHERE hash = ? AND expires > ?').bind(hash, Date.now()).first<{ way: Way; account: string }>();
  return row && { ...row, hash };
}

const nameTaken = async (db: D1Database, name: string) =>
  !!(await db.prepare('SELECT 1 FROM players WHERE name_key = ?').bind(name.toLowerCase()).first());

// what was earned, by game and then id, with the time
async function earnedBy(db: D1Database, player: string) {
  const { results } = await db
    .prepare('SELECT game, id, earned FROM achievements WHERE player = ? ORDER BY earned')
    .bind(player)
    .all<{ game: string; id: string; earned: number }>();
  const earned: Record<string, Record<string, number>> = Object.create(null);
  for (const row of results) {
    if (!Object.hasOwn(earned, row.game)) earned[row.game] = Object.create(null);
    earned[row.game][row.id] = row.earned;
  }
  return earned;
}

// the signed-in player's own profile
async function profile(db: D1Database, player: Player) {
  const now = Date.now();
  const [ways, apps] = await db.batch<Record<string, unknown>>([
    db.prepare('SELECT way FROM ways WHERE player = ? ORDER BY created').bind(player.id),
    db
      .prepare('SELECT id, label, created, used, expires FROM app_tokens WHERE player = ? AND expires > ? ORDER BY created')
      .bind(player.id, now),
  ]);
  return {
    name: player.name,
    public: !!player.public,
    since: player.created,
    ways: ways.results.map((row) => row.way as Way),
    apps: apps.results.map((row) => ({
      id: row.id as string,
      label: row.label as string,
      created: row.created as number,
      used: (row.used as number | null) ?? null,
      expires: row.expires as number,
    })),
    achievements: await earnedBy(db, player.id),
  };
}

// ---------- Signing in with an account ----------

// /api/oauth/<way>/start (POST, same-origin) sends the player to the service's own page, and the
// service sends them back to /api/oauth/<way>/callback (GET). Either way the player ends up on
// /profile/, whose address says how it went: ?signed-in, ?new (a name to pick), ?linked, or ?trouble=<what>.
async function oauth(request: Request, env: Env, url: URL): Promise<Response> {
  const match = /^\/api\/oauth\/([a-z]+)\/(start|callback)$/.exec(url.pathname);
  if (!match || !isWay(match[1])) return json({ error: 'Nothing here.' }, 404);
  const way = match[1];
  const step = match[2];
  if (step === 'start' && request.method !== 'POST') {
    return new Response(JSON.stringify({ error: 'Method not allowed.' }), {
      status: 405,
      headers: {
        'Content-Type': 'application/json; charset=utf-8',
        Allow: 'POST',
        'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff',
      },
    });
  }
  if (step === 'callback' && request.method !== 'GET') return json({ error: 'Nothing here.' }, 404);

  const back = `${url.origin}/api/oauth/${way}/callback`;
  const home = (how: string, cookies: string[] = [], status = 302) => {
    const headers = new Headers({
      Location: `${url.origin}/profile/?${how}&way=${way}`,
      'Cache-Control': 'no-store',
      'Referrer-Policy': 'no-referrer',
      'X-Content-Type-Options': 'nosniff',
    });
    for (const c of [ended(FLIGHT), ...cookies]) headers.append('Set-Cookie', c);
    return new Response(null, { status, headers });
  };
  const db = env.DB;
  if (!db) return home('trouble=failed', [], step === 'start' ? 303 : 302);

  if (step === 'start') {
    const secFetchSite = request.headers.get('Sec-Fetch-Site');
    if (request.headers.get('Origin') !== url.origin || (secFetchSite && secFetchSite !== 'same-origin')) {
      return json({ error: 'That came from another site.' }, 403);
    }
    const link = url.searchParams.has('link');
    let linkPlayer: string | null = null;
    if (link) {
      await ready(db);
      const current = await signedIn(db, request);
      if (!current) return home('trouble=expired', [], 303);
      linkPlayer = current.id;
    }
    const flight: Flight = { way, state: random(24), verifier: random(32), link };
    let page: URL;
    try {
      page = await signInPage(env, flight, back, url.origin);
    } catch (error) {
      console.warn(`${way} sign-in can't start:`, String(error));
      return home('trouble=failed', [], 303);
    }
    const value = link
      ? [way, flight.state, flight.verifier, '1', linkPlayer!].join('.')
      : [way, flight.state, flight.verifier, '0'].join('.');
    const headers = new Headers({
      Location: page.href,
      'Cache-Control': 'no-store',
      'Referrer-Policy': 'no-referrer',
      'X-Content-Type-Options': 'nosniff',
    });
    headers.append('Set-Cookie', cookie(FLIGHT, value, FLIGHT_MS));
    return new Response(null, { status: 303, headers });
  }

  // back from the service: the sign-in this browser started, with the state the service handed back
  const kept = cookieValue(request, FLIGHT, /^[a-z]+\.[A-Za-z0-9_-]{32}\.[A-Za-z0-9_-]{43}\.(?:0|1\.[A-Za-z0-9_-]{16,43})$/)?.split('.');
  const returnedState = url.searchParams.get('state') ?? '';
  if (!kept || kept[0] !== way || !returnedState || !(await timingSafeEqualText(kept[1], returnedState))) {
    return home('trouble=expired');
  }
  const linkPlayer = kept[3] === '1' ? kept[4] : null;
  const flight: Flight = { way, state: kept[1], verifier: kept[2], link: kept[3] === '1' };
  let account: string;
  try {
    account = await accountOf(env, flight, url, back);
  } catch (error) {
    if (error instanceof Cancelled) return home('trouble=cancelled');
    console.warn(`${way} sign-in refused:`, error instanceof WayError ? error.message : error);
    return home('trouble=failed');
  }

  try {
    await ready(db);
    const now = Date.now();
    const owner = await db.prepare('SELECT player FROM ways WHERE way = ? AND account = ?').bind(way, account).first<string>('player');
    // linking the account to the signed-in player who started the link flow: fail closed if the session ended or changed
    if (flight.link) {
      const player = await signedIn(db, request);
      if (!player || player.id !== linkPlayer) return home('trouble=expired');
      if (owner && owner !== player.id) return home('trouble=taken');
      if (!owner) {
        await db.batch([
          db.prepare('DELETE FROM ways WHERE player = ? AND way = ?').bind(player.id, way),
          db.prepare('INSERT INTO ways (way, account, player, created, used) VALUES (?, ?, ?, ?, ?)').bind(way, account, player.id, now, now),
        ]);
      }
      return home('linked');
    }
    // an account with a profile: signed in
    if (owner) {
      const session = await newSession(db, request, owner);
      await db.batch([db.prepare('UPDATE ways SET used = ? WHERE way = ? AND account = ?').bind(now, way, account), ...session.statements]);
      return home('signed-in', [session.cookie, ended(NEWCOMER)]);
    }
    // an account that's new here: its player picks a name next
    const token = random(32);
    await db.batch([
      db.prepare('DELETE FROM newcomers WHERE expires <= ?').bind(now),
      db.prepare('INSERT INTO newcomers (hash, way, account, expires) VALUES (?, ?, ?, ?)').bind(await hashOf(token), way, account, now + NEWCOMER_MS),
    ]);
    return home('new', [cookie(NEWCOMER, token, NEWCOMER_MS)]);
  } catch (error) {
    console.error(error);
    return home('trouble=failed');
  }
}

// ---------- The API ----------

const APP_CLIENT_ROUTES = new Set([
  '/api/app/token',
  '/api/app/device/start',
  '/api/app/device/poll',
  '/api/app/achievements',
  '/api/app/sign-out',
  '/api/reports',
]);

async function api(request: Request, env: Env, url: URL): Promise<Response> {
  const db = env.DB;
  if (!db) return json({ error: 'Profiles aren’t available on this copy of the site.' }, 503);
  const origin = request.headers.get('Origin');
  if (APP_CLIENT_ROUTES.has(url.pathname)) {
    // desktop/handheld app requests carry no Origin header; reject cross-site browser origins
    if ((origin !== null && origin !== url.origin) || request.headers.get('Sec-Fetch-Site') === 'cross-site') {
      return json({ error: 'That came from another site.' }, 403);
    }
  } else if (request.method !== 'GET' && request.method !== 'HEAD' && origin !== url.origin) {
    // only the site's own pages can change anything; the cookies' SameSite=Lax already keeps other
    // sites' forms out
    return json({ error: 'That came from another site.' }, 403);
  }
  try {
    await ready(db);
    const route = `${request.method} ${url.pathname}`;
    const mustSignIn = async () => {
      const player = await signedIn(db, request);
      if (!player) throw new Problem(401, 'Sign in first.');
      return player;
    };
    const mustSignInApp = async () => {
      const app = await signedInApp(db, request);
      if (!app) throw new Problem(401, 'That app sign-in is no longer active. Sign in again.');
      return app;
    };

    switch (route) {
      // the signed-in player, or else the service of an account that's new here and waits for a name
      case 'GET /api/me': {
        const player = await signedIn(db, request);
        if (player) return json({ player: await profile(db, player), pending: null });
        return json({ player: null, pending: (await newcomer(db, request))?.way ?? null });
      }

      case 'PATCH /api/me': {
        const player = await mustSignIn();
        const body = await readBody(request);
        if (typeof body.public !== 'boolean') throw new Problem(400, 'Nothing to change.');
        await db.prepare('UPDATE players SET public = ? WHERE id = ?').bind(body.public ? 1 : 0, player.id).run();
        return json({ player: await profile(db, { ...player, public: body.public ? 1 : 0 }) });
      }

      // everything about the player goes, at once
      case 'DELETE /api/me': {
        const player = await mustSignIn();
        await db.batch(
          ['achievements', 'app_tokens', 'app_grants', 'ways', 'sessions']
            .map((table) => db.prepare(`DELETE FROM ${table} WHERE player = ?`).bind(player.id))
            .concat(db.prepare('DELETE FROM players WHERE id = ?').bind(player.id)),
        );
        return json({ deleted: true }, 200, [ended(SESSION)]);
      }

      // all the site keeps about the player, as a file
      case 'GET /api/me/data': {
        const player = await mustSignIn();
        const [ways, sessions, apps] = await db.batch<Record<string, unknown>>([
          db.prepare('SELECT way, account, created, used FROM ways WHERE player = ? ORDER BY created').bind(player.id),
          db.prepare('SELECT created, expires FROM sessions WHERE player = ? ORDER BY created').bind(player.id),
          db.prepare('SELECT label, created, used, expires FROM app_tokens WHERE player = ? ORDER BY created').bind(player.id),
        ]);
        const when = (ms: unknown) => (typeof ms === 'number' ? new Date(ms).toISOString() : null);
        const earned = await earnedBy(db, player.id);
        const data = {
          site: url.origin,
          exported: when(Date.now()),
          player: { name: player.name, public: !!player.public, created: when(player.created) },
          signsInWith: ways.results.map((row) => ({ service: row.way, account: row.account, linked: when(row.created), lastUsed: when(row.used) })),
          sessions: sessions.results.map((row) => ({ started: when(row.created), ends: when(row.expires) })),
          apps: apps.results.map((row) => ({ label: row.label, signedIn: when(row.created), lastUsed: when(row.used), ends: when(row.expires) })),
          achievements: Object.entries(earned).flatMap(([game, ids]) =>
            Object.entries(ids).map(([id, at]) => ({ game, id, earned: when(at) })),
          ),
        };
        return new Response(JSON.stringify(data, null, 2), {
          headers: {
            'Content-Type': 'application/json; charset=utf-8',
            'Content-Disposition': `attachment; filename="dreamports-${player.name}.json"`,
            'Cache-Control': 'no-store',
            'X-Content-Type-Options': 'nosniff',
            'Referrer-Policy': 'no-referrer',
          },
        });
      }

      // the account that's new here gets its profile, by the name its player picked
      case 'POST /api/sign-up': {
        const body = await readBody(request);
        const arrival = await newcomer(db, request);
        if (!arrival) throw new Problem(410, 'That took too long. Sign in again.');
        const name = typeof body.name === 'string' ? body.name.trim() : '';
        if (!NAME_PATTERN.test(name)) throw new Problem(400, 'Pick a name of 3 to 20 letters, numbers, dashes or underscores.');
        if (body.age !== true) throw new Problem(400, `Profiles are for players aged ${MINIMUM_AGE} or older.`);
        if (await nameTaken(db, name)) throw new Problem(409, 'That name is taken. Try another one.');
        const player = { id: random(16), name, public: 0, created: Date.now() };
        const session = await newSession(db, request, player.id);
        try {
          await db.batch([
            db.prepare('INSERT INTO players (id, name, name_key, public, created) VALUES (?, ?, ?, 0, ?)').bind(player.id, name, name.toLowerCase(), player.created),
            db.prepare('INSERT INTO ways (way, account, player, created, used) VALUES (?, ?, ?, ?, ?)').bind(arrival.way, arrival.account, player.id, player.created, player.created),
            db.prepare('DELETE FROM newcomers WHERE hash = ?').bind(arrival.hash),
            ...session.statements,
          ]);
        } catch (error) {
          if (String(error).includes('players.name_key')) throw new Problem(409, 'Someone just took that name. Try another one.');
          if (String(error).includes('ways.')) throw new Problem(409, 'That account already has a profile. Sign in again.');
          throw error;
        }
        return json({ player: await profile(db, player) }, 200, [session.cookie, ended(NEWCOMER)]);
      }

      // the player changed their mind about the account that's new here
      case 'DELETE /api/sign-up': {
        const token = cookieValue(request, NEWCOMER);
        if (token) await db.prepare('DELETE FROM newcomers WHERE hash = ?').bind(await hashOf(token)).run();
        return json({ pending: null }, 200, [ended(NEWCOMER)]);
      }

      case 'POST /api/sign-out': {
        const token = cookieValue(request, SESSION);
        if (token) await db.prepare('DELETE FROM sessions WHERE hash = ?').bind(await hashOf(token)).run();
        return json({ player: null }, 200, [ended(SESSION)]);
      }

      // achievements from a game: one just earned, or what a device earned before signing in. The
      // earliest time wins. The answer has all the game's achievements on the profile, so the game
      // shows those earned on other devices too.
      case 'POST /api/achievements': {
        const body = await readBody(request);
        const game = typeof body.game === 'string' ? body.game : '';
        const player = await mustSignIn();
        const result = await saveAchievementsForGame(db, env, url, player.id, game, body.earned);
        return json(result);
      }

      // browser consent for an app waiting on http://127.0.0.1:<port>/callback
      case 'POST /api/app/loopback/approve': {
        const player = await mustSignIn();
        const body = await readBody(request);
        const port = validLoopbackPort(body.port);
        const state = typeof body.state === 'string' && PKCE_STATE_PATTERN.test(body.state) ? body.state : null;
        const challenge = typeof body.challenge === 'string' && PKCE_CHALLENGE_PATTERN.test(body.challenge) ? body.challenge : null;
        if (!port || !state || !challenge) throw new Problem(400, 'That app sign-in link wasn’t valid. Start again from the app.');
        const now = Date.now();
        await ensureAppTokenRoom(db, player.id, now);
        const label = cleanAppLabel(body.label);
        const code = random(32);
        await db
          .prepare(
            `INSERT INTO app_grants (hash, kind, user_code_hash, player, label, challenge, state, port, status, created, expires, polled)
             VALUES (?, 'loopback', NULL, ?, ?, ?, ?, ?, 'approved', ?, ?, 0)`,
          )
          .bind(await hashOf(`code:${code}`), player.id, label, challenge, state, port, now, now + APP_LOOPBACK_MS)
          .run();
        return json({ redirect: `http://127.0.0.1:${port}/callback?code=${code}&state=${state}` });
      }

      // exchange a one-time loopback code and its PKCE verifier for a scoped app token
      case 'POST /api/app/token': {
        const body = await readBody(request);
        const code = typeof body.code === 'string' && APP_CODE_PATTERN.test(body.code) ? body.code : null;
        const verifier = typeof body.verifier === 'string' && PKCE_VERIFIER_PATTERN.test(body.verifier) ? body.verifier : null;
        if (!code || !verifier) throw new Problem(400, 'That sign-in code wasn’t valid.');
        const now = Date.now();
        const codeHash = await hashOf(`code:${code}`);
        const grant = await db
          .prepare('SELECT player, label, challenge, status, expires FROM app_grants WHERE hash = ? AND kind = ?')
          .bind(codeHash, 'loopback')
          .first<{ player: string | null; label: string; challenge: string | null; status: string; expires: number }>();
        if (!grant || !grant.player || !grant.challenge || grant.status !== 'approved' || grant.expires <= now) {
          await db.prepare('DELETE FROM app_grants WHERE expires <= ?').bind(now).run();
          throw new Problem(400, 'That sign-in code has expired. Start again from the app.');
        }
        const computedChallenge = b64url(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(verifier)));
        if (!(await timingSafeEqualText(grant.challenge, computedChallenge))) {
          throw new Problem(403, 'That sign-in code didn’t match.');
        }
        const claimed = await db
          .prepare("DELETE FROM app_grants WHERE hash = ? AND kind = 'loopback' AND status = 'approved' AND expires > ?")
          .bind(codeHash, now)
          .run();
        if (!claimed.meta.changes) throw new Problem(400, 'That sign-in code was already used. Start again from the app.');
        const player = await db.prepare('SELECT name FROM players WHERE id = ?').bind(grant.player).first<{ name: string }>();
        if (!player) throw new Problem(404, 'That profile isn’t here any more.');
        const issued = await mintAppToken(db, grant.player, grant.label, now);
        return json({ token: issued.token, player: { name: player.name }, label: grant.label, expires: issued.expires });
      }

      // start a browserless device sign-in: the app shows user_code and polls with device_code
      case 'POST /api/app/device/start': {
        const body = await readBody(request);
        const now = Date.now();
        const expires = now + APP_DEVICE_MS;
        await db.prepare('DELETE FROM app_grants WHERE expires <= ?').bind(now).run();
        const label = cleanAppLabel(body.label);
        let rawUserCode = '';
        let userCodeHash = '';
        for (let attempt = 0; attempt < 8; attempt++) {
          const candidate = generateUserCode();
          const candidateHash = await hashOf(`user-code:${candidate}`);
          const exists = await db
            .prepare('SELECT 1 FROM app_grants WHERE user_code_hash = ? AND expires > ?')
            .bind(candidateHash, now)
            .first();
          if (!exists) {
            rawUserCode = candidate;
            userCodeHash = candidateHash;
            break;
          }
        }
        if (!rawUserCode) throw new Problem(503, 'Could not start device sign-in right now. Try again in a moment.');
        const deviceCode = random(32);
        await db
          .prepare(
            `INSERT INTO app_grants (hash, kind, user_code_hash, player, label, challenge, state, port, status, created, expires, polled)
             VALUES (?, 'device', ?, NULL, ?, NULL, NULL, NULL, 'pending', ?, ?, 0)`,
          )
          .bind(await hashOf(`device:${deviceCode}`), userCodeHash, label, now, expires)
          .run();
        const formatted = `${rawUserCode.slice(0, 4)}-${rawUserCode.slice(4)}`;
        return json({
          device_code: deviceCode,
          user_code: formatted,
          url: `${url.origin}/profile/?app=code`,
          expires_in: Math.floor(APP_DEVICE_MS / 1000),
          interval: APP_DEVICE_POLL_S,
        });
      }

      // browser looks up a pending device code so the player sees the app name before allowing it
      case 'POST /api/app/device/lookup': {
        await mustSignIn();
        const body = await readBody(request);
        const clean = normalizeUserCode(body.code);
        if (!clean) throw new Problem(400, 'Enter the 8-character code shown on your device.');
        const now = Date.now();
        const grant = await db
          .prepare("SELECT label, expires FROM app_grants WHERE user_code_hash = ? AND kind = 'device' AND status = 'pending' AND expires > ?")
          .bind(await hashOf(`user-code:${clean}`), now)
          .first<{ label: string; expires: number }>();
        if (!grant) throw new Problem(404, 'That code wasn’t found or has expired.');
        return json({ label: grant.label, expires: grant.expires });
      }

      case 'POST /api/app/device/approve': {
        const player = await mustSignIn();
        const body = await readBody(request);
        const clean = normalizeUserCode(body.code);
        if (!clean) throw new Problem(400, 'Enter the 8-character code shown on your device.');
        const now = Date.now();
        await ensureAppTokenRoom(db, player.id, now);
        const userCodeHash = await hashOf(`user-code:${clean}`);
        const grant = await db
          .prepare("SELECT label FROM app_grants WHERE user_code_hash = ? AND kind = 'device' AND status = 'pending' AND expires > ?")
          .bind(userCodeHash, now)
          .first<{ label: string }>();
        if (!grant) throw new Problem(404, 'That code wasn’t found or has expired.');
        const updated = await db
          .prepare("UPDATE app_grants SET status = 'approved', player = ? WHERE user_code_hash = ? AND kind = 'device' AND status = 'pending' AND expires > ?")
          .bind(player.id, userCodeHash, now)
          .run();
        if (!updated.meta.changes) throw new Problem(404, 'That code wasn’t found or has expired.');
        return json({ approved: true, label: grant.label });
      }

      case 'POST /api/app/device/deny': {
        await mustSignIn();
        const body = await readBody(request);
        const clean = normalizeUserCode(body.code);
        if (!clean) throw new Problem(400, 'Enter the 8-character code shown on your device.');
        const now = Date.now();
        const updated = await db
          .prepare("UPDATE app_grants SET status = 'denied' WHERE user_code_hash = ? AND kind = 'device' AND status = 'pending' AND expires > ?")
          .bind(await hashOf(`user-code:${clean}`), now)
          .run();
        if (!updated.meta.changes) throw new Problem(404, 'That code wasn’t found or has expired.');
        return json({ denied: true });
      }

      case 'POST /api/app/device/poll': {
        const body = await readBody(request);
        const deviceCode = typeof body.device_code === 'string' && APP_CODE_PATTERN.test(body.device_code) ? body.device_code : null;
        if (!deviceCode) throw new Problem(400, 'That sign-in code wasn’t valid.');
        const now = Date.now();
        const deviceHash = await hashOf(`device:${deviceCode}`);
        const grant = await db
          .prepare("SELECT player, label, status, expires FROM app_grants WHERE hash = ? AND kind = 'device'")
          .bind(deviceHash)
          .first<{ player: string | null; label: string; status: string; expires: number }>();
        if (!grant || grant.expires <= now) {
          await db.prepare('DELETE FROM app_grants WHERE hash = ? OR expires <= ?').bind(deviceHash, now).run();
          return json({ status: 'expired', error: 'That sign-in code has expired.' }, 410);
        }
        if (grant.status === 'denied') {
          await db.prepare('DELETE FROM app_grants WHERE hash = ?').bind(deviceHash).run();
          return json({ status: 'cancelled' });
        }
        if (grant.status !== 'approved' || !grant.player) {
          await db.prepare('UPDATE app_grants SET polled = ? WHERE hash = ?').bind(now, deviceHash).run();
          return json({ status: 'pending' });
        }
        const claimed = await db
          .prepare("DELETE FROM app_grants WHERE hash = ? AND kind = 'device' AND status = 'approved' AND expires > ?")
          .bind(deviceHash, now)
          .run();
        if (!claimed.meta.changes) return json({ status: 'expired', error: 'That sign-in code was already used.' }, 410);
        const player = await db.prepare('SELECT name FROM players WHERE id = ?').bind(grant.player).first<{ name: string }>();
        if (!player) throw new Problem(404, 'That profile isn’t here any more.');
        const issued = await mintAppToken(db, grant.player, grant.label, now);
        return json({ status: 'approved', token: issued.token, player: { name: player.name }, label: grant.label, expires: issued.expires });
      }

      case 'GET /api/app/achievements': {
        const app = await mustSignInApp();
        const game = url.searchParams.get('game');
        if (game !== null) {
          const known = GAME_PATTERN.test(game) ? await knownAchievementsOf(env, url, game) : null;
          if (!known) throw new Problem(400, 'That game doesn’t keep achievements here.');
          return json({ player: { name: app.name }, game, earned: (await earnedBy(db, app.player))[game] ?? {} });
        }
        return json({ player: { name: app.name }, achievements: await earnedBy(db, app.player) });
      }

      case 'POST /api/app/achievements': {
        const app = await mustSignInApp();
        const body = await readBody(request);
        if (typeof body.game === 'string') {
          const result = await saveAchievementsForGame(db, env, url, app.player, body.game, body.earned);
          return json(result);
        }
        if (body.games && typeof body.games === 'object' && !Array.isArray(body.games)) {
          const entries = Object.entries(body.games);
          if (entries.length > 50) throw new Problem(400, 'That’s too many games at once.');
          let saved = 0;
          for (const [game, given] of entries) {
            const result = await saveAchievementsForGame(db, env, url, app.player, game, given);
            saved += result.saved;
          }
          return json({ saved, achievements: await earnedBy(db, app.player) });
        }
        throw new Problem(400, 'No achievements were sent.');
      }

      case 'POST /api/app/sign-out': {
        const app = await mustSignInApp();
        await db.prepare('DELETE FROM app_tokens WHERE id = ? AND player = ?').bind(app.id, app.player).run();
        return json({ signedOut: true });
      }
    }

    // an account the player no longer signs in with; the last one stays
    const unlink = /^\/api\/me\/ways\/([a-z]+)$/.exec(url.pathname);
    if (unlink && request.method === 'DELETE') {
      const player = await mustSignIn();
      const way = unlink[1];
      const ways = (await profile(db, player)).ways;
      if (!isWay(way) || !ways.includes(way)) throw new Problem(404, 'That account isn’t linked to your profile.');
      // one statement, so two at once can't both take a way and leave none
      const gone = await db
        .prepare('DELETE FROM ways WHERE player = ?1 AND way = ?2 AND (SELECT COUNT(*) FROM ways WHERE player = ?1) > 1')
        .bind(player.id, way)
        .run();
      if (!gone.meta.changes) throw new Problem(400, 'That’s your only way in, so it stays.');
      // whoever signed in through that account on another device is signed out, and app tokens are taken away
      const token = cookieValue(request, SESSION)!;
      await db.batch([
        db.prepare('DELETE FROM sessions WHERE player = ? AND hash != ?').bind(player.id, await hashOf(token)),
        db.prepare('DELETE FROM app_tokens WHERE player = ?').bind(player.id),
      ]);
      return json({ player: await profile(db, player) });
    }

    // an app sign-in token the player took away
    const revokeApp = /^\/api\/me\/apps\/([A-Za-z0-9_-]{16,32})$/.exec(url.pathname);
    if (revokeApp && request.method === 'DELETE') {
      const player = await mustSignIn();
      const appId = revokeApp[1];
      if (!APP_ID_PATTERN.test(appId)) throw new Problem(404, 'That app sign-in wasn’t found.');
      const gone = await db.prepare('DELETE FROM app_tokens WHERE id = ? AND player = ?').bind(appId, player.id).run();
      if (!gone.meta.changes) throw new Problem(404, 'That app sign-in wasn’t found.');
      return json({ player: await profile(db, player) });
    }

    if (url.pathname === '/api/reports' || url.pathname.startsWith('/api/reports/')) return await reports(request, env, db, url);

    // a public profile; a private one, like a missing one, isn't there
    const named = /^\/api\/players\/([^/]+)$/.exec(url.pathname);
    if (named && request.method === 'GET') {
      const name = named[1];
      const player = NAME_PATTERN.test(name)
        ? await db.prepare('SELECT id, name, created FROM players WHERE name_key = ? AND public = 1').bind(name.toLowerCase()).first<Player>()
        : null;
      if (!player) throw new Problem(404, 'There’s no public profile by that name.');
      return json({ player: { name: player.name, since: player.created, achievements: await earnedBy(db, player.id) } });
    }
    throw new Problem(404, 'Nothing here.');
  } catch (error) {
    if (error instanceof Problem) return json({ error: error.message }, error.status);
    console.error(error);
    return json({ error: 'Something went wrong. Try again in a moment.' }, 500);
  }
}

// ---------- Known achievements ----------

const knownAchievements = new Map<string, Set<string>>();

async function knownAchievementsOf(env: Env, url: URL, game: string): Promise<Set<string> | null> {
  const cached = knownAchievements.get(game);
  if (cached) return cached;
  const response = await env.ASSETS.fetch(new URL(achievementsDataOf(game), url));
  if (!response.ok) return null;
  let list: unknown;
  try {
    list = await response.json();
  } catch {
    return null;
  }
  if (!Array.isArray(list)) return null;
  const ids = new Set<string>();
  for (const item of list) {
    const id = item && typeof item === 'object' ? (item as { id?: unknown }).id : null;
    if (typeof id === 'string' && ACHIEVEMENT_PATTERN.test(id)) ids.add(id);
  }
  if (!ids.size) return null;
  knownAchievements.set(game, ids);
  return ids;
}

// ---------- Reports ----------

const TURNSTILE_TEST_SECRET = '1x0000000000000000000000000000000AA';

// the owner's tools, which read the reports and say which they have (tools/reports.mjs), by the key only they hold
async function ownerAsks(request: Request, env: Env) {
  const key = env.REPORTS_KEY;
  const given = request.headers.get('Authorization') ?? '';
  if (!key || key.length < 32 || !given.startsWith('Bearer ')) return false;
  return timingSafeEqualText(given.slice('Bearer '.length), key);
}

// whether Turnstile says a person sent this: its token is checked with Cloudflare, once, and bound to this site's host.
// With no secret, a copy of the site takes no report, except one run locally with REPORTS_UNCHECKED set in .dev.vars.
async function passes(env: Env, token: unknown, address: string, hostname: string) {
  if (!env.TURNSTILE_SECRET) return env.REPORTS_UNCHECKED === 'on this computer';
  if (typeof token !== 'string' || !token || token.length > 2048) return false;
  const payload: Record<string, string> = { secret: env.TURNSTILE_SECRET, response: token };
  if (address) payload.remoteip = address;
  const answer = await fetch('https://challenges.cloudflare.com/turnstile/v0/siteverify', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  if (!answer.ok) return false;
  const result = await answer.json<{ success?: boolean; hostname?: string }>().catch(() => null);
  if (result?.success !== true) return false;
  if (env.TURNSTILE_SECRET === TURNSTILE_TEST_SECRET) return true;
  return typeof result.hostname === 'string' && result.hostname.toLowerCase() === hostname.toLowerCase();
}

async function reports(request: Request, env: Env, db: D1Database, url: URL): Promise<Response> {
  const now = Date.now();
  const route = `${request.method} ${url.pathname}`;
  switch (route) {
    // what the settings need to send one: Turnstile's public key, and whether the site still takes reports today
    case 'GET /api/reports/open': {
      const today = await db.prepare('SELECT COUNT(*) AS n FROM reports WHERE created > ?').bind(now - DAY).first<number>('n');
      return json({ sitekey: env.TURNSTILE_SITEKEY ?? null, open: (today ?? 0) < REPORTS_A_DAY_IN_ALL });
    }
    case 'POST /api/reports': {
      const text = await readTextLimited(request, MOST_PACKED + MOST_SAVES_PACKED + 4096, 'That’s too long to send.');
      let sent: Record<string, unknown>;
      try {
        const parsed: unknown = JSON.parse(text);
        if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) throw new Error();
        sent = parsed as Record<string, unknown>;
      } catch {
        throw new Problem(400, 'The request wasn’t readable.');
      }
      const report = readReport(sent.report);
      if (typeof report === 'string') throw new Problem(400, report);
      const address = request.headers.get('CF-Connecting-IP') ?? '';
      // a player signed in to the launcher, which has no browser to run Turnstile in, is someone the site knows already
      const app = await signedInApp(db, request);
      // check Turnstile before inflating gzip saves so unauthenticated traffic cannot spend decompression CPU/memory
      if (!app && !(await passes(env, sent.token, address, url.hostname))) throw new Problem(403, 'That couldn’t be checked. Try again.');
      if (!(await savesUnpack(report))) throw new Problem(400, 'Its save isn’t a save.');
      // who sent it, for a day: never the address itself, nor the player
      const sender = await hashOf(`${app ? `player ${app.player}` : address} ${Math.floor(now / DAY)} ${env.TURNSTILE_SECRET ?? ''}`);
      const hash = await hashOf(JSON.stringify(report));
      const cutoff = now - KEPT_DAYS * DAY;
      const counts = await db.batch<{ n: number }>([
        db.prepare('SELECT COUNT(*) AS n FROM reports WHERE hash = ?').bind(hash),
        db.prepare('SELECT COUNT(*) AS n FROM reports WHERE sender = ? AND created > ?').bind(sender, now - HOUR),
        db.prepare('SELECT COUNT(*) AS n FROM reports WHERE sender = ? AND created > ?').bind(sender, now - DAY),
        db.prepare('SELECT COUNT(*) AS n FROM reports WHERE created > ?').bind(now - DAY),
        db.prepare('SELECT COALESCE(SUM(bytes), 0) AS n FROM reports WHERE created >= ?').bind(cutoff),
      ]);
      const [same, hour, day, all, bytes] = counts.map((result) => result.results[0]?.n ?? 0);
      // the same report again is the one already kept
      if (same) return json({ ok: true });
      if (hour >= REPORTS_AN_HOUR || day >= REPORTS_A_DAY) throw new Problem(429, 'That’s a lot of reports. Try again later.');
      if (all >= REPORTS_A_DAY_IN_ALL || bytes >= REPORTS_BYTES_IN_ALL) throw new Problem(429, 'We’ve had all the reports we can take today. Try again tomorrow.');
      const id = random(12);
      const size = report.held.length + report.saves.reduce((sum, save) => sum + save.packed.length, 0);
      await db.batch([
        db.prepare('DELETE FROM reports WHERE created < ?').bind(cutoff),
        db.prepare('DELETE FROM report_saves WHERE report NOT IN (SELECT id FROM reports)'),
        db.prepare('INSERT OR IGNORE INTO reports (id, created, sender, hash, game, reason, start, kept_save, frames, buttons, held, bytes) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)')
          .bind(id, now, sender, hash, report.game, report.reason, report.start, report.keptSave ? 1 : 0, report.frames, report.buttons.join(' '), report.held, size),
        // only for the report just kept: a report already there, by its hash, keeps the saves it came with
        ...report.saves.map((save) => db.prepare('INSERT OR IGNORE INTO report_saves (report, key, packed) SELECT id, ?, ? FROM reports WHERE id = ?').bind(save.key, save.packed, id)),
      ]);
      return json({ ok: true }, 201);
    }
    // the owner's tools: the reports since one, oldest first, a few at a time, with nothing of who sent them
    case 'GET /api/reports': {
      if (!(await ownerAsks(request, env))) throw new Problem(404, 'Nothing here.');
      const after = Number(url.searchParams.get('after') ?? 0);
      const rows = await db.prepare('SELECT id, created, game, reason, start, kept_save, frames, buttons, held FROM reports WHERE created > ? ORDER BY created LIMIT 50')
        .bind(Number.isFinite(after) ? after : 0).all<Record<string, unknown>>();
      if (!rows.results.length) return json({ reports: [] });
      // each with the saves its game began from
      const saves = await db.prepare(`SELECT report, key, packed FROM report_saves WHERE report IN (${rows.results.map(() => '?').join(', ')})`)
        .bind(...rows.results.map((row) => row.id)).all<{ report: string; key: string; packed: string }>();
      return json({ reports: rows.results.map((row) => ({ ...row, saves: saves.results.filter((save) => save.report === row.id).map(({ key, packed }) => ({ key, packed })) })) });
    }
    default:
      throw new Problem(404, 'Nothing here.');
  }
}

// ---------- Pages ----------

// /players/<name>/ is one page for every player, the built /players/ page, which asks the API for the
// player named in its address
async function playerPage(request: Request, env: Env, url: URL) {
  if (url.pathname === '/players/') return Response.redirect(new URL('/', url).href, 302);
  const match = /^\/players\/([^/]+)(\/?)$/.exec(url.pathname);
  const name = match?.[1] ?? '';
  if (!NAME_PATTERN.test(name)) return env.ASSETS.fetch(request);
  if (!match![2]) return Response.redirect(new URL(`/players/${name}/${url.search}`, url).href, 308);
  const page = await env.ASSETS.fetch(new Request(new URL('/players/', url), request));
  return new Response(page.body, { status: page.ok ? 200 : page.status, headers: page.headers });
}

// The page of a launcher nobody is signed in to, which it opens in the player's browser (launcher/report.c)
const LAUNCHERS_PAGE = /^http:\/\/127\.0\.0\.1:\d{1,5}$/;
// a form's letters take three times their room at most
const REPORT_FORM_MAX = 3 * (MOST_PACKED + MOST_SAVES_PACKED + 4096);

// /report/ sends a launcher's report, as Turnstile's check only runs in a browser. The launcher's page posts the report
// here, and it comes back inside the built page, whose script has it checked and sends it (src/scripts/report.ts).
// Nothing is kept until then. It's taken from the player's own computer alone: another site's page could have everyone
// who opens it send one of its making.
async function reportPage(request: Request, env: Env, url: URL): Promise<Response> {
  let status = 200;
  let handed: { report: unknown } | { error: string };
  try {
    if (!LAUNCHERS_PAGE.test(request.headers.get('Origin') ?? '')) throw new Problem(403, 'That didn’t come from the launcher.');
    const form = new URLSearchParams(await readTextLimited(request, REPORT_FORM_MAX, 'That’s too long to send.'));
    let sent: unknown = null;
    try {
      sent = JSON.parse(form.get('report') ?? '');
    } catch {
      // not a report, as readReport says
    }
    const report = readReport(sent);
    if (typeof report === 'string') throw new Problem(400, report);
    handed = { report };
  } catch (error) {
    if (!(error instanceof Problem)) throw error;
    status = error.status;
    handed = { error: error.message };
  }
  const page = await env.ASSETS.fetch(new Request(new URL('/report/', url)));
  if (!page.ok) return new Response('This copy of the site has no page for reports.', { status: 503 });
  const data = `<script type="application/json" id="dp-report">${JSON.stringify(handed).replace(/</g, '\\u003c')}</script>`;
  const headers = new Headers(page.headers);
  headers.delete('Content-Length');
  headers.delete('ETag');
  headers.set('Cache-Control', 'no-store');
  return new Response((await page.text()).replace('</body>', () => `${data}</body>`), { status, headers });
}
