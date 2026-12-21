// Unit and security boundary tests for app sign-in (loopback PKCE, device codes, and scoped
// bearer tokens) executed against the bundled Worker and an in-memory SQLite D1 adapter.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { after, beforeEach, test } from 'node:test';

const work = mkdtempSync(join(tmpdir(), 'dreamports-app-auth-'));
after(() => rmSync(work, { recursive: true, force: true }));

const { build } = await import('esbuild');
const out = join(work, 'worker-bundle.mjs');
await build({
  entryPoints: ['worker/index.ts'],
  bundle: true,
  format: 'esm',
  platform: 'browser',
  outfile: out,
});
const worker = (await import(`file://${out}`)).default;

function createSqliteD1() {
  const sqlite = new DatabaseSync(':memory:');
  sqlite.exec('PRAGMA foreign_keys = ON');
  const makeStmt = (sql, binds = []) => ({
    bind(...args) {
      return makeStmt(sql, args);
    },
    async first(col) {
      const row = sqlite.prepare(sql).get(...binds);
      if (row === undefined) return null;
      return col ? (row[col] ?? null) : row;
    },
    async all() {
      const results = sqlite.prepare(sql).all(...binds);
      return { results };
    },
    async run() {
      const info = sqlite.prepare(sql).run(...binds);
      return { meta: { changes: Number(info.changes ?? 0) } };
    },
    _isSelect: /^\s*SELECT\b/i.test(sql),
  });
  return {
    sqlite,
    prepare(sql) {
      return makeStmt(sql);
    },
    async batch(stmts) {
      sqlite.exec('BEGIN');
      try {
        const results = [];
        for (const stmt of stmts) {
          results.push(stmt._isSelect ? await stmt.all() : await stmt.run());
        }
        sqlite.exec('COMMIT');
        return results;
      } catch (err) {
        sqlite.exec('ROLLBACK');
        throw err;
      }
    },
  };
}

const b64url = (buf) => Buffer.from(buf).toString('base64url');
const sha256B64 = (text) => b64url(createHash('sha256').update(text).digest());

const ORIGIN = 'https://dreamports.net';
const ACHIEVEMENTS = {
  'sonic-advance': [
    { id: 'first-ring', title: 'First Ring', description: 'Collect one ring.' },
    { id: 'zone-one', title: 'Zone Clear', description: 'Clear Neo Green Hill.' },
  ],
  'mega-man': [
    { id: 'cut-man', title: 'Cut Man', description: 'Defeat Cut Man.' },
  ],
};

function makeEnv(db) {
  return {
    DB: db,
    ASSETS: {
      async fetch(req) {
        const url = req instanceof URL ? req : new URL(typeof req === 'string' ? req : req.url);
        const match = /^\/achievements\/([a-z0-9-]+)\.json$/.exec(url.pathname);
        if (match && ACHIEVEMENTS[match[1]]) {
          return new Response(JSON.stringify(ACHIEVEMENTS[match[1]]), {
            headers: { 'Content-Type': 'application/json' },
          });
        }
        return new Response('Not found', { status: 404 });
      },
    },
  };
}

async function seedPlayer(db, { id = 'player_alice_12345', name = 'alice', ways = ['github', 'discord'], sessionSecret = 'S'.repeat(43) } = {}) {
  const now = Date.now();
  await worker.fetch(new Request(`${ORIGIN}/api/me`), makeEnv(db));
  db.sqlite
    .prepare('INSERT INTO players (id, name, name_key, public, created) VALUES (?, ?, ?, 1, ?)')
    .run(id, name, name.toLowerCase(), now - 10_000);
  for (let i = 0; i < ways.length; i++) {
    db.sqlite
      .prepare('INSERT INTO ways (way, account, player, created, used) VALUES (?, ?, ?, ?, ?)')
      .run(ways[i], `${name}_${ways[i]}_acct`, id, now - 9_000 + i, now - 5_000);
  }
  db.sqlite
    .prepare('INSERT INTO sessions (hash, player, created, expires) VALUES (?, ?, ?, ?)')
    .run(sha256B64(sessionSecret), id, now - 5_000, now + 86_400_000);
  return {
    id,
    name,
    cookie: `__Host-dreamports=${sessionSecret}`,
  };
}

const postBrowser = (env, path, cookie, body, origin = ORIGIN) =>
  worker.fetch(
    new Request(`${ORIGIN}${path}`, {
      method: 'POST',
      headers: {
        Origin: origin,
        Cookie: cookie,
        'Content-Type': 'application/json',
      },
      body: JSON.stringify(body),
    }),
    env,
  );

const postApp = (env, path, body, headers = {}) =>
  worker.fetch(
    new Request(`${ORIGIN}${path}`, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        ...headers,
      },
      body: JSON.stringify(body),
    }),
    env,
  );

const db = createSqliteD1();
const env = makeEnv(db);
await worker.fetch(new Request(`${ORIGIN}/api/me`), env);

beforeEach(() => {
  for (const table of ['achievements', 'app_tokens', 'app_grants', 'ways', 'sessions', 'newcomers', 'players', 'reports']) {
    db.sqlite.exec(`DELETE FROM ${table}`);
  }
});

test('loopback PKCE flow mints scoped token, stores hashed code/token, and enforces single-use and verifier checks', async () => {
  const alice = await seedPlayer(db);
  const verifier = 'v'.repeat(50);
  const challenge = sha256B64(verifier);
  const state = 'state_0123456789abcdef';

  const approveRes = await postBrowser(env, '/api/app/loopback/approve', alice.cookie, {
    port: 49152,
    state,
    challenge,
    label: '  Dreamports\n\tDesktop  ',
  });
  assert.equal(approveRes.status, 200);
  const approveData = await approveRes.json();
  const cbUrl = new URL(approveData.redirect);
  assert.equal(cbUrl.protocol, 'http:');
  assert.equal(cbUrl.hostname, '127.0.0.1');
  assert.equal(cbUrl.port, '49152');
  assert.equal(cbUrl.pathname, '/callback');
  assert.equal(cbUrl.searchParams.get('state'), state);
  const code = cbUrl.searchParams.get('code');
  assert.match(code, /^[A-Za-z0-9_-]{43}$/);
  assert.ok(!approveData.redirect.includes('dpa_'), 'raw bearer token must never appear in loopback URL');

  // grant row stores hashed code only
  const grantRow = db.sqlite.prepare('SELECT hash, kind, label FROM app_grants').get();
  assert.equal(grantRow.kind, 'loopback');
  assert.equal(grantRow.label, 'Dreamports Desktop');
  assert.notEqual(grantRow.hash, code);
  assert.equal(grantRow.hash, sha256B64(`code:${code}`));

  // wrong verifier rejected with 403
  const wrongRes = await postApp(env, '/api/app/token', { code, verifier: 'w'.repeat(50) });
  assert.equal(wrongRes.status, 403);

  // cross-site Origin or Sec-Fetch-Site rejected on /api/app/token
  const evilOriginRes = await postApp(env, '/api/app/token', { code, verifier }, { Origin: 'https://evil.example' });
  assert.equal(evilOriginRes.status, 403);
  const evilFetchRes = await postApp(env, '/api/app/token', { code, verifier }, { 'Sec-Fetch-Site': 'cross-site' });
  assert.equal(evilFetchRes.status, 403);

  // matching verifier exchanges for scoped dpa_ token
  const tokenRes = await postApp(env, '/api/app/token', { code, verifier });
  assert.equal(tokenRes.status, 200);
  const tokenData = await tokenRes.json();
  assert.match(tokenData.token, /^dpa_[A-Za-z0-9_-]{43}$/);
  assert.equal(tokenData.player.name, 'alice');
  assert.equal(tokenData.label, 'Dreamports Desktop');
  assert.ok(tokenData.expires > Date.now());

  // code is consumed and replay fails
  const replayRes = await postApp(env, '/api/app/token', { code, verifier });
  assert.equal(replayRes.status, 400);

  // token is hashed at rest in app_tokens
  const tokenRow = db.sqlite.prepare('SELECT id, hash, label FROM app_tokens').get();
  assert.notEqual(tokenRow.hash, tokenData.token);
  assert.equal(tokenRow.hash, sha256B64(tokenData.token));
  assert.equal(tokenRow.label, 'Dreamports Desktop');

  // invalid loopback ports rejected
  for (const badPort of [80, 0, 1023, 65536, '49152', 49152.5, null]) {
    const res = await postBrowser(env, '/api/app/loopback/approve', alice.cookie, {
      port: badPort,
      state,
      challenge,
      label: 'Bad',
    });
    assert.equal(res.status, 400, `port ${String(badPort)} must fail`);
  }

  // expired loopback code rejected
  const approveExp = await postBrowser(env, '/api/app/loopback/approve', alice.cookie, {
    port: 50000,
    state,
    challenge,
    label: 'Expired App',
  });
  const expCode = new URL((await approveExp.json()).redirect).searchParams.get('code');
  db.sqlite.prepare('UPDATE app_grants SET expires = ?').run(Date.now() - 1000);
  const expRes = await postApp(env, '/api/app/token', { code: expCode, verifier });
  assert.equal(expRes.status, 400);
});

test('device code flow supports unambiguous codes, lookup/consent, deny/expiry, and single-use poll claim', async () => {
  const alice = await seedPlayer(db);

  // Start flow
  const startRes = await postApp(env, '/api/app/device/start', { label: 'Steam Deck' });
  assert.equal(startRes.status, 200);
  const startData = await startRes.json();
  assert.match(startData.device_code, /^[A-Za-z0-9_-]{43}$/);
  assert.match(startData.user_code, /^[ABCDEFGHJKLMNPQRSTUVWXYZ23456789]{4}-[ABCDEFGHJKLMNPQRSTUVWXYZ23456789]{4}$/);
  assert.equal(startData.url, `${ORIGIN}/profile/?app=code`);
  assert.equal(startData.expires_in, 600);
  assert.equal(startData.interval, 5);

  // Poll while pending
  const poll1 = await postApp(env, '/api/app/device/poll', { device_code: startData.device_code });
  assert.equal(poll1.status, 200);
  assert.equal((await poll1.json()).status, 'pending');

  // Lookup accepts tolerant formatting (spaces/lowercase/no dash) and requires session
  const unauthLookup = await worker.fetch(
    new Request(`${ORIGIN}/api/app/device/lookup`, {
      method: 'POST',
      headers: { Origin: ORIGIN, 'Content-Type': 'application/json' },
      body: JSON.stringify({ code: startData.user_code }),
    }),
    env,
  );
  assert.equal(unauthLookup.status, 401);

  const normalizedInput = startData.user_code.replace('-', ' ').toLowerCase();
  const lookupRes = await postBrowser(env, '/api/app/device/lookup', alice.cookie, { code: normalizedInput });
  assert.equal(lookupRes.status, 200);
  assert.equal((await lookupRes.json()).label, 'Steam Deck');

  // Approve in browser -> poll returns approved token once, then 410 on replay
  const appRes = await postBrowser(env, '/api/app/device/approve', alice.cookie, { code: normalizedInput });
  assert.equal(appRes.status, 200);
  assert.equal((await appRes.json()).approved, true);

  const poll2 = await postApp(env, '/api/app/device/poll', { device_code: startData.device_code });
  assert.equal(poll2.status, 200);
  const approved = await poll2.json();
  assert.equal(approved.status, 'approved');
  assert.match(approved.token, /^dpa_[A-Za-z0-9_-]{43}$/);
  assert.equal(approved.player.name, 'alice');

  const pollReplay = await postApp(env, '/api/app/device/poll', { device_code: startData.device_code });
  assert.equal(pollReplay.status, 410);

  // Denial flow
  const deniedStart = await (await postApp(env, '/api/app/device/start', { label: 'Handheld 2' })).json();
  const denyRes = await postBrowser(env, '/api/app/device/deny', alice.cookie, { code: deniedStart.user_code });
  assert.equal(denyRes.status, 200);
  const pollDenied = await postApp(env, '/api/app/device/poll', { device_code: deniedStart.device_code });
  assert.equal(pollDenied.status, 200);
  assert.equal((await pollDenied.json()).status, 'cancelled');
  const pollAfterDeny = await postApp(env, '/api/app/device/poll', { device_code: deniedStart.device_code });
  assert.equal(pollAfterDeny.status, 410);

  // Expired device code -> 404 lookup and 410 poll
  const expStart = await (await postApp(env, '/api/app/device/start', { label: 'Old App' })).json();
  db.sqlite.prepare('UPDATE app_grants SET expires = ? WHERE hash = ?').run(Date.now() - 1, sha256B64(`device:${expStart.device_code}`));
  assert.equal((await postBrowser(env, '/api/app/device/lookup', alice.cookie, { code: expStart.user_code })).status, 404);
  assert.equal((await postApp(env, '/api/app/device/poll', { device_code: expStart.device_code })).status, 410);
});

test('scoped app token reads and writes achievements with earliest-timestamp merge, signs out cleanly, and fails closed on profile/account routes', async () => {
  const alice = await seedPlayer(db);
  const verifier = 'k'.repeat(48);
  const approve = await (
    await postBrowser(env, '/api/app/loopback/approve', alice.cookie, {
      port: 49200,
      state: 's'.repeat(24),
      challenge: sha256B64(verifier),
      label: 'Desktop Launcher',
    })
  ).json();
  const code = new URL(approve.redirect).searchParams.get('code');
  const { token } = await (await postApp(env, '/api/app/token', { code, verifier })).json();
  const bearerHeaders = { Authorization: `Bearer ${token}` };

  // POST single-game achievement, earliest timestamp wins
  const tEarly = Date.UTC(2026, 2, 10);
  const tLate = Date.UTC(2026, 3, 10);
  const save1 = await postApp(env, '/api/app/achievements', {
    game: 'sonic-advance',
    earned: { 'first-ring': tLate, 'unknown-ach': tEarly },
  }, bearerHeaders);
  assert.equal(save1.status, 200);
  assert.deepEqual((await save1.json()).earned, { 'first-ring': tLate });

  const save2 = await postApp(env, '/api/app/achievements', {
    game: 'sonic-advance',
    earned: { 'first-ring': tEarly, 'zone-one': tLate },
  }, bearerHeaders);
  assert.equal(save2.status, 200);
  assert.deepEqual((await save2.json()).earned, { 'first-ring': tEarly, 'zone-one': tLate });

  // POST multi-game sync
  const multi = await postApp(env, '/api/app/achievements', {
    games: { 'mega-man': { 'cut-man': tEarly } },
  }, bearerHeaders);
  assert.equal(multi.status, 200);
  const multiData = await multi.json();
  assert.deepEqual(multiData.achievements['mega-man'], { 'cut-man': tEarly });

  // Unknown game rejected
  const badGame = await postApp(env, '/api/app/achievements', { game: 'fake-game', earned: { a: tEarly } }, bearerHeaders);
  assert.equal(badGame.status, 400);

  // GET all & filtered achievements
  const getAll = await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: bearerHeaders }), env);
  assert.equal(getAll.status, 200);
  const getAllData = await getAll.json();
  assert.equal(getAllData.player.name, 'alice');
  assert.deepEqual(getAllData.achievements['mega-man'], { 'cut-man': tEarly });

  const getOne = await worker.fetch(new Request(`${ORIGIN}/api/app/achievements?game=sonic-advance`, { headers: bearerHeaders }), env);
  assert.equal(getOne.status, 200);
  assert.deepEqual((await getOne.json()).earned, { 'first-ring': tEarly, 'zone-one': tLate });

  // Privilege escalation boundary: Bearer dpa_... MUST never authenticate profile or account routes
  const meWithAppToken = await worker.fetch(new Request(`${ORIGIN}/api/me`, { headers: bearerHeaders }), env);
  assert.equal(meWithAppToken.status, 200);
  assert.equal((await meWithAppToken.json()).player, null);

  const spoofedOrigin = { ...bearerHeaders, Origin: ORIGIN };
  const forbiddenChecks = [
    ['PATCH', '/api/me', { ...spoofedOrigin, 'Content-Type': 'application/json' }, { public: false }],
    ['DELETE', '/api/me', spoofedOrigin],
    ['GET', '/api/me/data', bearerHeaders],
    ['DELETE', '/api/me/ways/github', spoofedOrigin],
    ['DELETE', '/api/me/apps/some_app_id_123456', spoofedOrigin],
    ['POST', '/api/app/loopback/approve', { ...spoofedOrigin, 'Content-Type': 'application/json' }, { port: 49200, state: 's'.repeat(24), challenge: sha256B64(verifier) }],
    ['POST', '/api/app/device/approve', { ...spoofedOrigin, 'Content-Type': 'application/json' }, { code: 'ABCD-EFGH' }],
    ['POST', '/api/app/device/lookup', { ...spoofedOrigin, 'Content-Type': 'application/json' }, { code: 'ABCD-EFGH' }],
  ];
  for (const [method, path, headers, body] of forbiddenChecks) {
    const res = await worker.fetch(
      new Request(`${ORIGIN}${path}`, {
        method,
        headers,
        body: body ? JSON.stringify(body) : undefined,
      }),
      env,
    );
    assert.ok(res.status === 401 || res.status === 403, `${method} ${path} with app token must fail (got ${res.status})`);
  }

  // App sign-out revokes immediately
  const outRes = await postApp(env, '/api/app/sign-out', {}, bearerHeaders);
  assert.equal(outRes.status, 200);
  assert.equal((await outRes.json()).signedOut, true);
  const afterOut = await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: bearerHeaders }), env);
  assert.equal(afterOut.status, 401);
});

test('profile list, data export, per-app revoke, unlink revocation, account delete, and 20-token cap work safely', async () => {
  const alice = await seedPlayer(db, { id: 'player_alice_1', name: 'alice', ways: ['github', 'discord'], sessionSecret: 'A'.repeat(43) });
  const bob = await seedPlayer(db, { id: 'player_bob_2', name: 'bob', ways: ['github'], sessionSecret: 'B'.repeat(43) });

  const issueFor = async (player, label) => {
    const verifier = `${label.replace(/[^A-Za-z0-9_-]/g, '_')}_verifier_`.padEnd(48, 'x');
    const approveRes = await postBrowser(env, '/api/app/loopback/approve', player.cookie, {
      port: 49300,
      state: 'state_abcdef0123456789',
      challenge: sha256B64(verifier),
      label,
    });
    assert.equal(approveRes.status, 200);
    const app = await approveRes.json();
    const code = new URL(app.redirect).searchParams.get('code');
    const tokenRes = await postApp(env, '/api/app/token', { code, verifier });
    assert.equal(tokenRes.status, 200);
    return (await tokenRes.json()).token;
  };

  const token1 = await issueFor(alice, 'Laptop');
  const token2 = await issueFor(alice, 'Handheld');
  const bobToken = await issueFor(bob, 'Bob Box');

  // /api/me and /api/me/data return safe app metadata without hashes or tokens
  const meRes = await worker.fetch(new Request(`${ORIGIN}/api/me`, { headers: { Cookie: alice.cookie } }), env);
  const meData = await meRes.json();
  assert.equal(meData.player.apps.length, 2);
  const serializedMe = JSON.stringify(meData);
  assert.ok(!serializedMe.includes('hash') && !serializedMe.includes(token1) && !serializedMe.includes(token2));

  const exportRes = await worker.fetch(new Request(`${ORIGIN}/api/me/data`, { headers: { Cookie: alice.cookie } }), env);
  const exportData = await exportRes.json();
  assert.equal(exportData.apps.length, 2);
  assert.deepEqual(exportData.apps.map((a) => a.label), ['Laptop', 'Handheld']);

  // Bob cannot revoke Alice's app token
  const laptopId = meData.player.apps[0].id;
  const bobRevoke = await worker.fetch(
    new Request(`${ORIGIN}/api/me/apps/${laptopId}`, { method: 'DELETE', headers: { Origin: ORIGIN, Cookie: bob.cookie } }),
    env,
  );
  assert.equal(bobRevoke.status, 404);

  // Alice revokes Laptop only -> token1 dies, token2 keeps working
  const aliceRevoke = await worker.fetch(
    new Request(`${ORIGIN}/api/me/apps/${laptopId}`, { method: 'DELETE', headers: { Origin: ORIGIN, Cookie: alice.cookie } }),
    env,
  );
  assert.equal(aliceRevoke.status, 200);
  assert.equal((await aliceRevoke.json()).player.apps.length, 1);
  assert.equal((await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: { Authorization: `Bearer ${token1}` } }), env)).status, 401);
  assert.equal((await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: { Authorization: `Bearer ${token2}` } }), env)).status, 200);

  // Unlinking a sign-in way revokes Alice's remaining app tokens
  const unlinkRes = await worker.fetch(
    new Request(`${ORIGIN}/api/me/ways/discord`, { method: 'DELETE', headers: { Origin: ORIGIN, Cookie: alice.cookie } }),
    env,
  );
  assert.equal(unlinkRes.status, 200);
  assert.equal((await unlinkRes.json()).player.apps.length, 0);
  assert.equal((await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: { Authorization: `Bearer ${token2}` } }), env)).status, 401);

  // Deleting Bob's profile removes Bob's app_tokens and app_grants
  const delRes = await worker.fetch(
    new Request(`${ORIGIN}/api/me`, { method: 'DELETE', headers: { Origin: ORIGIN, Cookie: bob.cookie } }),
    env,
  );
  assert.equal(delRes.status, 200);
  assert.equal((await worker.fetch(new Request(`${ORIGIN}/api/app/achievements`, { headers: { Authorization: `Bearer ${bobToken}` } }), env)).status, 401);
  assert.equal(db.sqlite.prepare('SELECT COUNT(*) AS n FROM app_tokens WHERE player = ?').get(bob.id).n, 0);

  // 20-active-token cap enforced cleanly for Alice
  for (let i = 0; i < 20; i++) await issueFor(alice, `App ${i}`);
  const overCap = await postBrowser(env, '/api/app/loopback/approve', alice.cookie, {
    port: 49300,
    state: 'state_abcdef0123456789',
    challenge: sha256B64('v'.repeat(48)),
    label: 'App 21',
  });
  assert.equal(overCap.status, 400);
});

test('POST /api/reports accepts desktop native requests without Origin while blocking cross-site requests', async () => {
  const env = {
    ...makeEnv(db),
    REPORTS_UNCHECKED: 'on this computer',
    REPORTS_KEY: 'reports-secret-key-0123456789abcdef',
  };
  const validReport = {
    game: 'sonic-advance/c',
    reason: 'looked',
    start: '',
    keptSave: false,
    saves: [],
    frames: 360,
    buttons: ['A'],
    held: '0.0,1e.1,1e.0',
  };

  // Native desktop client request (no Origin, no Sec-Fetch-Site) is allowed through origin guard.
  const nativePost = await worker.fetch(
    new Request(`${ORIGIN}/api/reports`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ report: validReport, token: '' }),
    }),
    env,
  );
  assert.equal(nativePost.status, 201);
  const posted = await nativePost.json();
  assert.equal(posted.ok, true);

  // Cross-site Origin and Sec-Fetch-Site remain rejected with 403.
  const badOrigin = await worker.fetch(
    new Request(`${ORIGIN}/api/reports`, {
      method: 'POST',
      headers: { Origin: 'https://evil.example', 'Content-Type': 'application/json' },
      body: JSON.stringify({ report: validReport, token: '' }),
    }),
    env,
  );
  assert.equal(badOrigin.status, 403);

  const badFetchSite = await worker.fetch(
    new Request(`${ORIGIN}/api/reports`, {
      method: 'POST',
      headers: { 'Sec-Fetch-Site': 'cross-site', 'Content-Type': 'application/json' },
      body: JSON.stringify({ report: validReport, token: '' }),
    }),
    env,
  );
  assert.equal(badFetchSite.status, 403);
});

test('a signed-in launcher\'s report needs no Turnstile, and is counted by its player with nothing of who it was', async () => {
  const player = await seedPlayer(db);
  const token = `dpa_${'k'.repeat(43)}`, now = Date.now();
  db.sqlite.prepare('INSERT INTO app_tokens (id, hash, player, label, created, used, expires) VALUES (?, ?, ?, ?, ?, NULL, ?)')
    .run('t_alice', sha256B64(token), player.id, 'Test', now, now + 86_400_000);
  db.sqlite.exec('DELETE FROM reports');
  const live = { ...makeEnv(db), TURNSTILE_SITEKEY: 'a-site-key', TURNSTILE_SECRET: 'a-secret' };
  let from = 0;
  const send = (frames, bearer) => postApp(live, '/api/reports', { report: { game: 'mega-man/c', reason: 'looked', frames, buttons: ['A'], held: '0.0,1e.1' }, token: '' },
    { 'CF-Connecting-IP': `192.0.2.${++from}`, ...(bearer ? { Authorization: `Bearer ${bearer}` } : {}) });

  assert.equal((await send(400)).status, 403, 'nobody signed in, and no word from Turnstile');
  assert.equal((await send(400, `dpa_${'x'.repeat(43)}`)).status, 403, 'nor with a sign-in that isn\'t one');
  for (let i = 0; i < 5; i++) assert.equal((await send(400 + i, token)).status, 201);
  assert.equal((await send(500, token)).status, 429, 'the hour\'s limit is the player\'s, wherever they send from');
  const kept = db.sqlite.prepare('SELECT * FROM reports').all();
  assert.equal(kept.length, 5);
  assert.equal(new Set(kept.map((row) => row.sender)).size, 1);
  assert.ok(![player.id, player.name, token, '192.0.2.'].some((word) => JSON.stringify(kept).includes(word)));
});

test('/report/ gives a launcher\'s report back inside its own page, and only one posted from this computer', async () => {
  const page = '<!doctype html><html><body><h1>Report a problem</h1></body></html>';
  const paged = { ...makeEnv(db), ASSETS: { fetch: async (req) => (new URL(req.url).pathname === '/report/'
    ? new Response(req.method === 'GET' ? page : null, { headers: { 'Content-Type': 'text/html', 'Content-Security-Policy': 'default-src \'self\'', ETag: '"built"', 'Content-Length': '999' } })
    : new Response('Not found', { status: 404 })) } };
  const report = { game: 'mega-man/c', reason: 'looked', start: 'a=1&b=2', keptSave: true, saves: [{ key: 'mega-man.save', packed: 'S0xKBgA=' }], frames: 400, buttons: ['A'], held: '0.0,1e.1' };
  const post = (origin, body, headers = {}) => worker.fetch(new Request(`${ORIGIN}/report/`, { method: 'POST', headers: { ...(origin ? { Origin: origin } : {}), ...headers }, body }), paged);
  const inside = async (answer) => JSON.parse(/<script type="application\/json" id="dp-report">(.*?)<\/script><\/body>/.exec(await answer.text())[1]);
  const form = (value) => new URLSearchParams({ report: typeof value === 'string' ? value : JSON.stringify(value) });

  const given = await post('http://127.0.0.1:41234', form(report));
  assert.equal(given.status, 200);
  assert.equal(given.headers.get('Cache-Control'), 'no-store');
  assert.equal(given.headers.get('ETag'), null);
  assert.equal(given.headers.get('Content-Length'), null);
  assert.match(given.headers.get('Content-Security-Policy'), /default-src 'self'/);
  assert.deepEqual(await inside(given), { report });

  for (const origin of [null, 'null', 'https://evil.example', 'http://127.0.0.1.evil.example', 'http://127.0.0.1:41234.evil.example', 'https://127.0.0.1:41234', ORIGIN]) {
    const refused = await post(origin, form(report));
    assert.equal(refused.status, 403, String(origin));
    assert.deepEqual(Object.keys(await inside(refused)), ['error'], String(origin));
  }
  for (const value of ['', 'null', '{', '</script><script>alert(1)</script>', { ...report, reason: '</script>' }, { ...report, game: '../x' }]) {
    const wrong = await post('http://127.0.0.1:41234', form(value));
    assert.equal(wrong.status, 400);
    const text = await wrong.clone().text();
    assert.equal(text.match(/<\/script>/g).length, 1, 'nothing sent can end the page\'s own script');
    assert.deepEqual(Object.keys(await inside(wrong)), ['error']);
  }
  assert.equal((await post('http://127.0.0.1:41234', form('x'.repeat(300_000)))).status, 413);
  const byHand = await worker.fetch(new Request(`${ORIGIN}/report/`), paged);
  assert.equal(await byHand.text(), page, 'opened by hand it\'s the page as built');
  assert.equal(db.sqlite.prepare('SELECT COUNT(*) AS n FROM reports').get().n, 0, 'and it keeps nothing');
});
