// Tests of what keeps dreamports.net up to date with main (docs/LIVE-SITE.md): what's wrong with a page's cards, when
// main is put live and when an issue opens, a whole run against a stand-in for the site and GitHub, and what the
// workflows themselves say. npm run check runs them. The games are made up.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { test } from 'node:test';
import { problemsWith } from '../../src/lib/cards.mjs';
import { TITLE, liveProblems, run, watch } from './watch.mjs';

const made = (game, ported, gameplay, screen = true) => ({
  game,
  entry: { title: `${game} Dreamport`, ...(screen ? { screen: { clip: '/media/x' } } : {}) },
  proof: { ported: { percent: ported }, gameplay: gameplay === null ? null : { percent: gameplay } },
});
const meter = (label, text, width) => `<span class="meter"><span class="meter-head"><span>${label}</span><span class="meter-num">${text}</span></span><span class="meter-bar" aria-hidden="true"><i style="width: ${width}%"></i></span></span>`;
const numbers = (ported, gameplay) => `${meter('Code ported', ...ported)}<details><summary>${meter('Gameplay proven', ...gameplay)}</summary></details>`;
// a version's numbers in a block of its own: on a game's page, hidden unless it's the one Play opens, and in the Make
// row under its language's name
const block = (language, ported, gameplay, hidden = false) => `<div class="plays" data-language="${language}"${hidden ? ' hidden' : ''}>${numbers(ported, gameplay)}</div>`;
const section = (language, ported, gameplay) => `<div class="mk-lang" data-language="${language}"><h4>${language}</h4>${numbers(ported, gameplay)}<p class="mk-next">x</p></div>`;
// a game's card with one version's numbers, on its own page and in the Make row
const card = (id, ported, gameplay) => `<dialog class="card view" id="${id}" data-card="x">${id.startsWith('inspect-') ? block('js', ported, gameplay) : section('js', ported, gameplay)}</dialog>`;
const slot = (id, numbers) => `<a class="slot" href="/make/x/" data-card="make-${id}" data-title="x" data-numbers="${numbers}" draggable="false"></a>`;

// the pages of a made-up game at 5.35% and 10.53%, each with the launcher's other cards beside its own
const PAGES = {
  '/dreamports/one-dreamport/': card('inspect-one-dreamport', ['5%', 5.35], ['11%', 10.53]) + card('make-one-dreamport', ['1%', 1], ['1%', 1]),
  '/make/one/': card('inspect-one-dreamport', ['1%', 1], ['1%', 1]) + card('make-one-dreamport', ['5%', 5.35], ['11%', 10.53]),
  '/make/': slot('one-dreamport', 'Code ported 5% · Gameplay proven 11%'),
};
const reader = (pages = PAGES) => path => pages[path] ?? null;
const one = made('one', 5.35, 10.53);

test('pages that show what the proof makes have nothing wrong', async () => {
  assert.deepEqual(await problemsWith([one], reader()), []);
});

test('a number under 1% is read as the page writes it, with its sign escaped', async () => {
  const small = made('one', 5.35, 0.56);
  const pages = {
    '/dreamports/one-dreamport/': card('inspect-one-dreamport', ['5%', 5.35], ['&lt;1%', 0.56]),
    '/make/one/': card('make-one-dreamport', ['5%', 5.35], ['&lt;1%', 0.56]),
    '/make/': slot('one-dreamport', 'Code ported 5% · Gameplay proven &lt;1%'),
  };
  assert.deepEqual(await problemsWith([small], reader(pages)), []);
});

test('a card in the Make row showing old numbers is found, and the page and the number named', async () => {
  const stale = { ...PAGES, '/make/one/': card('make-one-dreamport', ['4%', 4.37], ['5%', 5.26]) };
  const problems = await problemsWith([one], reader(stale));
  assert.equal(problems.length, 2);
  assert.match(problems[0], /^\/make\/one\/: one Dreamport's card in the Make row shows Code ported 4% .*makes 5% \(5\.35%\)/);
  assert.match(problems[1], /Gameplay proven 5% .*makes 11% \(10\.53%\)/);
});

test('a card in the Dreamports row showing old numbers is found', async () => {
  const stale = { ...PAGES, '/dreamports/one-dreamport/': card('inspect-one-dreamport', ['4%', 4.37], ['11%', 10.53]) };
  const [problem, ...rest] = await problemsWith([one], reader(stale));
  assert.match(problem, /in the Dreamports row shows Code ported 4%/);
  assert.deepEqual(rest, []);
});

test('a bar that disagrees with its number is found, as a % can round the same', async () => {
  const stale = { ...PAGES, '/make/one/': card('make-one-dreamport', ['5%', 4.9], ['11%', 10.53]) };
  assert.match((await problemsWith([one], reader(stale)))[0], /its bar at 4\.9%/);
});

test('a place in the Make row with old numbers, or none, is found', async () => {
  const old = { ...PAGES, '/make/': slot('one-dreamport', 'Code ported 4% · Gameplay proven 5%') };
  assert.match((await problemsWith([one], reader(old)))[0], /says "Code ported 4% · Gameplay proven 5%"/);
  assert.match((await problemsWith([one], reader({ ...PAGES, '/make/': '' })))[0], /has no numbers in the Make row/);
});

// a made-up game with a version in C too, at 2% and 0%, and its pages: in the Make row a section each, C's first and the
// others folded under Other languages, and on its own page a block each, with only C's showing, as Play opens it
const both = { ...one, versions: [{ language: 'c', proof: { ported: { percent: 2 }, gameplay: { percent: 0 } } }] };
const JS = [['5%', 5.35], ['11%', 10.53]], C = [['2%', 2], ['0%', 0]];
const inspectBoth = (js = JS, c = C, hidden = { js: true, c: false }) => `<dialog class="card view" id="inspect-one-dreamport" data-card="x">${block('c', ...c, hidden.c)}${block('js', ...js, hidden.js)}</dialog>`;
const makeBoth = (c = C, js = JS) => `<dialog class="card view" id="make-one-dreamport" data-card="x">${section('c', ...c)}<details class="mk-others"><summary>Other languages</summary>${section('js', ...js)}</details></dialog>`;
const BOTH = { ...PAGES, '/dreamports/one-dreamport/': inspectBoth(), '/make/one/': makeBoth(), '/make/': slot('one-dreamport', 'Code ported 2% · Gameplay proven 0%') };

test('a place in the Make row shows the numbers of the version Play opens, C when it has one', async () => {
  // its JavaScript version's numbers, as every place showed before #2101, with no word saying which
  const [problem, ...rest] = await problemsWith([both], reader({ ...BOTH, '/make/': PAGES['/make/'] }));
  assert.equal(problem, '/make/: one Dreamport\'s place in the Make row says "Code ported 5% · Gameplay proven 11%", and its proof makes "Code ported 2% · Gameplay proven 0%".');
  assert.deepEqual(rest, []);
  // a game whose only version is in C shows it there too
  const onlyC = { ...made('one', 2, 0), language: 'c' };
  assert.deepEqual(await problemsWith([onlyC], reader({ ...PAGES, '/dreamports/one-dreamport/': card('inspect-one-dreamport', ...C).replace('"js"', '"c"'), '/make/one/': card('make-one-dreamport', ...C).replace('"js"', '"c"'), '/make/': BOTH['/make/'] })), []);
});

test('a version in another language has its own numbers on the card in the Make row, the one Play opens first', async () => {
  assert.deepEqual(await problemsWith([both], reader(BOTH)), []);
  assert.match((await problemsWith([both], reader({ ...BOTH, '/make/one/': PAGES['/make/one/'] })))[0], /^\/make\/one\/: .* in the Make row has no numbers for its version in C\.$/);
  const [problem, ...rest] = await problemsWith([both], reader({ ...BOTH, '/make/one/': makeBoth([['1%', 1], ['0%', 0]]) }));
  assert.match(problem, /in the Make row shows Code ported 1% .*makes 2% \(2%\), for its version in C\.$/);
  assert.deepEqual(rest, []);
  // JavaScript's numbers first, and C's under Other languages
  const swapped = makeBoth().replace(/data-language="c"/, 'data-language="tmp"').replace(/data-language="js"/, 'data-language="c"').replace(/data-language="tmp"/, 'data-language="js"');
  const wrong = await problemsWith([both], reader({ ...BOTH, '/make/one/': swapped }));
  assert.equal(wrong.length, 5);
  assert.match(wrong.at(-1), /shows the numbers of its version in JavaScript first, and Play opens the one in C\.$/);
});

test('a game\'s own page keeps each version\'s numbers apart, under their plain names', async () => {
  // a page with one version's numbers only
  const [first, second, ...rest] = await problemsWith([both], reader({ ...BOTH, '/dreamports/one-dreamport/': PAGES['/dreamports/one-dreamport/'] }));
  assert.match(first, /^\/dreamports\/one-dreamport\/: .* shows the numbers of its version in JavaScript at first, and Play opens the one in C\.$/);
  assert.match(second, /in the Dreamports row has no numbers for its version in C\.$/);
  assert.deepEqual(rest, []);
  // old numbers in one version's block, and the other's right
  const stale = await problemsWith([both], reader({ ...BOTH, '/dreamports/one-dreamport/': inspectBoth(JS, [['1%', 1], ['0%', 0]]) }));
  assert.equal(stale.length, 1);
  assert.match(stale[0], /in the Dreamports row shows Code ported 1% .*makes 2% \(2%\), for its version in C\.$/);
  // one version's numbers in the other's block
  assert.equal((await problemsWith([both], reader({ ...BOTH, '/dreamports/one-dreamport/': inspectBoth(C, JS) }))).length, 4);
});

test('a game\'s own page shows first the numbers of the version Play opens, C when it has one', async () => {
  const wrong = await problemsWith([both], reader({ ...BOTH, '/dreamports/one-dreamport/': inspectBoth(JS, C, { js: false, c: true }) }));
  assert.equal(wrong.length, 2);
  assert.match(wrong[0], /shows the numbers of its version in JavaScript at first, and Play opens the one in C\.$/);
  assert.match(wrong[1], /hides the numbers of its version in C, the one Play opens\.$/);
  // both showing at once
  assert.equal((await problemsWith([both], reader({ ...BOTH, '/dreamports/one-dreamport/': inspectBoth(JS, C, { js: false, c: false }) }))).length, 1);
  // a game with one version shows it, whatever its language
  assert.match((await problemsWith([one], reader({ ...PAGES, '/dreamports/one-dreamport/': PAGES['/dreamports/one-dreamport/'].replace('data-language="js"', 'data-language="js" hidden') })))[0], /hides the numbers of its version in JavaScript, the one Play opens\.$/);
});

test('a missing page or a card that isn\'t on it is found', async () => {
  const { '/make/one/': _, ...gone } = PAGES;
  assert.match((await problemsWith([one], reader(gone)))[0], /^\/make\/one\/: .* has no page/);
  assert.match((await problemsWith([one], reader({ ...PAGES, '/make/one/': '<p>' })))[0], /isn't on its page/);
});

test('only the cards a game has are looked for', async () => {
  // no code yet: only in the Make row
  const fresh = made('new', 0, 0);
  const pages = { '/make/new/': card('make-new-dreamport', ['0%', 0], ['0%', 0]), '/make/': slot('new-dreamport', 'Code ported 0% · Gameplay proven 0%') };
  assert.deepEqual(await problemsWith([fresh], reader(pages)), []);
  // no capture yet: not in the Make row
  const noCapture = made('bare', 5.35, 10.53, false);
  assert.deepEqual(await problemsWith([noCapture], reader({ '/dreamports/bare-dreamport/': card('inspect-bare-dreamport', ['5%', 5.35], ['11%', 10.53]) })), []);
  // every part proven: not in the Make row any more
  const done = made('done', 100, 100);
  assert.deepEqual(await problemsWith([done], reader({ '/dreamports/done-dreamport/': card('inspect-done-dreamport', ['100%', 100], ['100%', 100]) })), []);
});

test('a number not measured yet shows as that', async () => {
  const none = made('none', 5.35, null);
  const pages = {
    '/dreamports/none-dreamport/': card('inspect-none-dreamport', ['5%', 5.35], ['Not measured yet', 0]),
    '/make/none/': card('make-none-dreamport', ['5%', 5.35], ['Not measured yet', 0]),
    '/make/': slot('none-dreamport', 'Code ported 5% · Gameplay proven not measured yet'),
  };
  assert.deepEqual(await problemsWith([none], reader(pages)), []);
});

// a run of watch on a made-up clock, in minutes, with what the site shows at each moment
async function clocked({ behindUntil = Infinity, ...rest }) {
  let time = 0, looks = 0;
  const found = await watch({
    minute: 1,
    now: () => time,
    sleep: async (by) => { time += by; },
    problems: async () => {
      looks++;
      return time >= behindUntil ? [] : ['behind'];
    },
    ...rest,
  });
  return { found: found.length > 0, minutes: Math.round(time), looks };
}

test('the first look is a single one, so a merge goes live with no wait', async () => {
  assert.deepEqual(await clocked({}), { found: true, minutes: 0, looks: 1 });
  assert.deepEqual(await clocked({ behindUntil: 0 }), { found: false, minutes: 0, looks: 1 });
});

test('the last look gives what went live a few minutes to show, and ends as soon as it does', async () => {
  const never = await clocked({ wait: 3 });
  assert.deepEqual([never.found, never.minutes], [true, 3]);
  const soon = await clocked({ wait: 3, behindUntil: 0.9 });
  assert.deepEqual([soon.found, soon.minutes], [false, 1]);
  assert.ok(soon.looks < never.looks);
});

// a stand-in for dreamports.net, built from the commit `stale`, and GitHub's API; from the look numbered `shows` on, the
// site is built from the commit `new`, `read` is when it read the games' tasks, and `runs` are the Make pages workflow's
// runs, the newest first
async function standIn({ stale = 'old' } = {}) {
  const state = { commit: stale, looks: 0, issues: [], comments: [] };
  const server = createServer((request, response) => {
    let text = '';
    request.on('data', (part) => { text += part; });
    request.on('end', () => {
      const { pathname } = new URL(request.url, 'http://x');
      const send = (body, status = 200) => {
        response.writeHead(status, { 'Content-Type': 'application/json' });
        response.end(typeof body === 'string' ? body : JSON.stringify(body));
      };
      if (pathname === '/build.json') {
        if (++state.looks === state.shows) state.commit = 'new';
        return send({ commit: state.commit });
      }
      if (pathname === '/make/github.json' && state.read) return send({ one: { read: state.read, steps: [], free: 0 } });
      if (pathname === '/repos/x/y/actions/workflows/make-pages.yml/runs' && state.runs) return send({ workflow_runs: state.runs });
      // main's commits in order, oldest first, as GitHub's compare answers for two of them
      const compare = /^\/repos\/x\/y\/compare\/([^.]+)\.\.\.([^.]+)$/.exec(pathname);
      if (compare) {
        const [base, later] = [state.main?.indexOf(compare[1]) ?? -1, state.main?.indexOf(compare[2]) ?? -1];
        if (base < 0 || later < 0) return send({ message: 'Not Found' }, 404);
        return send({ status: later > base ? 'ahead' : later < base ? 'behind' : 'identical' });
      }
      if (pathname === '/repos/x/y/issues' && request.method === 'GET') return send(state.issues.filter(issue => issue.state === 'open'));
      if (pathname === '/repos/x/y/issues') {
        assert.equal(request.headers.authorization, 'Bearer made-up');
        const issue = { number: state.issues.length + 1, state: 'open', user: { login: 'github-actions[bot]' }, ...JSON.parse(text) };
        state.issues.push(issue);
        return send(issue);
      }
      const assign = /^\/repos\/x\/y\/issues\/(\d+)\/assignees$/.exec(pathname);
      if (assign) {
        if (state.unassignable) return send({}, 422);
        Object.assign(state.issues[Number(assign[1]) - 1], JSON.parse(text));
        return send({});
      }
      const comment = /^\/repos\/x\/y\/issues\/(\d+)\/comments$/.exec(pathname);
      if (comment) {
        state.comments.push(JSON.parse(text).body);
        return send({});
      }
      const patch = /^\/repos\/x\/y\/issues\/(\d+)$/.exec(pathname);
      if (patch) {
        Object.assign(state.issues[Number(patch[1]) - 1], JSON.parse(text));
        return send({});
      }
      if (PAGES[pathname]) {
        response.writeHead(200, { 'Content-Type': 'text/html' });
        return response.end(PAGES[pathname]);
      }
      return send('', 404);
    });
  });
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
  const url = `http://127.0.0.1:${server.address().port}`;
  return { state, url, close: () => server.close() };
}

const options = (stand, head, extra = {}) => ({
  site: stand.url,
  head,
  list: [one],
  minute: 20,
  log: () => {},
  behind: () => { stand.state.behind = (stand.state.behind ?? 0) + 1; },
  github: { repository: 'x/y', api: stand.url, token: 'made-up', run: 'https://example.test/run' },
  ...extra,
});

test('a site behind main is left at once for the workflow to put main live, with no issue', async () => {
  const stand = await standIn();
  try {
    assert.equal(await run(options(stand, 'new')), true);
    assert.equal(stand.state.behind, 1);
    assert.equal(stand.state.looks, 1);
    assert.deepEqual(stand.state.issues, []);

    // what the workflow put live takes a moment to show, for which the last look waits: no issue at all, and nothing more
    // to do on the next first look
    Object.assign(stand.state, { looks: 0, shows: 3 });
    assert.equal(await run(options(stand, 'new', { last: true, minute: 1000 })), true);
    assert.equal(stand.state.looks, 3);
    assert.equal(await run(options(stand, 'new')), true);
    assert.equal(stand.state.behind, 1);
    assert.deepEqual(stand.state.issues, []);
    assert.deepEqual(await liveProblems(stand.url, 'new', [one]), []);
  } finally {
    stand.close();
  }
});

test('a task that changed after the site read them has main put live again, even if its own run never came', async () => {
  const stand = await standIn({ stale: 'same' });
  const said = [];
  const look = async (extra) => {
    stand.state.behind = 0;
    assert.equal(await run(options(stand, 'same', { log: line => said.push(line), ...extra })), true);
    return stand.state.behind;
  };
  const at = (created_at, conclusion = 'success') => ({ created_at, conclusion });
  try {
    // the site has nothing to say of them, or GitHub refuses to: the run goes on, and says so
    assert.equal(await look(), 0);
    stand.state.read = '2026-12-22T04:10:00.500Z';
    assert.equal(await look(), 0);
    assert.equal(said.filter(line => /^::warning::Whether a game's tasks changed .* isn't known/.test(line)).length, 2);
    // read after the last change, as when the merge that closed the task put main live first
    stand.state.runs = [at('2026-12-22T04:09:30Z')];
    assert.equal(await look(), 0);
    // so soon before that GitHub's lists may not have had it yet
    stand.state.runs.unshift(at('2026-12-22T04:09:58Z'));
    assert.equal(await look(), 1);
    stand.state.runs.shift();
    // what isn't a game's task ran nothing, so it changed nothing
    stand.state.runs.unshift(at('2026-12-22T04:20:00Z', 'skipped'));
    assert.equal(await look(), 0);
    // a claim since then, whose run still goes on, or failed to start this one
    stand.state.runs.unshift(at('2026-12-22T04:21:00Z', null));
    assert.equal(await look(), 1);
    stand.state.runs[0].conclusion = 'failure';
    assert.equal(await look(), 1);
    // the last look is about main, and says nothing of tasks
    assert.equal(await look({ last: true }), 0);
    stand.state.read = '2026-12-22T04:22:00.000Z';
    assert.equal(await look(), 0);
    assert.equal(said.filter(line => line.startsWith('::warning::')).length, 2);
    assert.deepEqual(stand.state.issues, []);
  } finally {
    stand.close();
  }
});

test('a site built from a later commit of main\'s is up to date, and closes the issue a run for an earlier one opened', async () => {
  // a run looks at a merge, and a bot's commit, which starts no run, lands after it and goes live first (#1530)
  const stand = await standIn({ stale: 'bot-commit' });
  stand.state.main = ['older', 'merge', 'bot-commit'];
  stand.state.issues.push({ number: 1, state: 'open', title: TITLE, labels: ['bug'], user: { login: 'github-actions[bot]' } });
  try {
    assert.equal(await run(options(stand, 'merge')), true);
    assert.equal(stand.state.behind, undefined);
    assert.equal(stand.state.issues[0].state, 'closed');

    // one built from an earlier commit, or one GitHub can't place on main, is still behind
    stand.state.commit = 'older';
    assert.match((await liveProblems(stand.url, 'merge', [one], later => Promise.resolve(stand.state.main.indexOf(later) > 1)))[0], /built from older.*main is at merge/);
    stand.state.commit = 'elsewhere';
    assert.equal(await run(options(stand, 'merge', { last: true })), false);
    assert.match(stand.state.issues.at(-1).body, /built from elsewhe/);
  } finally {
    stand.close();
  }
});

test('a site still behind on the last look opens one issue, which says what it found, and no more after it', async () => {
  const stand = await standIn({ stale: 'old-commit' });
  try {
    assert.equal(await run(options(stand, 'new-commit', { last: true })), false);
    assert.equal(stand.state.issues.length, 1);
    const [issue] = stand.state.issues;
    assert.equal(issue.title, TITLE);
    assert.deepEqual(issue.labels, ['bug']);
    assert.deepEqual(issue.assignees, ['x']);
    assert.match(issue.body, /built from old-com.*main is at new-com/);
    assert.match(issue.body, /https:\/\/example\.test\/run/);

    // the next runs: still behind, the same issue, and no second failure to mail anyone about
    assert.equal(await run(options(stand, 'new-commit', { last: true })), true);
    assert.equal(stand.state.issues.length, 1);

    // an update goes live: the issue closes itself, with a word to say so
    stand.state.commit = 'new-commit';
    assert.equal(await run(options(stand, 'new-commit')), true);
    assert.equal(stand.state.issues[0].state, 'closed');
    assert.equal(stand.state.issues[0].state_reason, 'completed');
    assert.match(stand.state.comments[0], /up to date/);
  } finally {
    stand.close();
  }
});

test('an issue opens even when its owner can\'t be assigned', async () => {
  const stand = await standIn();
  stand.state.unassignable = true;
  try {
    assert.equal(await run(options(stand, 'new', { last: true })), false);
    assert.equal(stand.state.issues.length, 1);
    assert.equal(stand.state.issues[0].assignees, undefined);
  } finally {
    stand.close();
  }
});

test('a site at the right commit that shows the wrong numbers is still behind', async () => {
  const stand = await standIn({ stale: 'same' });
  try {
    const wrong = made('one', 40.26, 13.89);
    const found = await liveProblems(stand.url, 'same', [wrong]);
    assert.ok(found.some(problem => /Code ported 5% .*makes 40%/.test(problem)));
  } finally {
    stand.close();
  }
});

test('a site that doesn\'t answer, or a build with no commit, counts as behind', async () => {
  const found = await liveProblems('http://127.0.0.1:9', 'abcdef1234', [one]);
  assert.match(found[0], /built from a commit it doesn't name, and main is at abcdef1/);
});

test('an outage issue opened by someone other than the bot is ignored, and malformed build commits are rejected', async () => {
  const stand = await standIn({ stale: '../../evil' });
  stand.state.issues.push({ number: 1, state: 'open', title: TITLE, labels: ['bug'], user: { login: 'attacker' } });
  try {
    // non-bot spoofed issue does not suppress opening the real bot alert, and invalid commit is rejected
    assert.equal(await run(options(stand, 'new-commit', { last: true })), false);
    assert.equal(stand.state.issues.length, 2);
    assert.equal(stand.state.issues[0].state, 'open');
    assert.equal(stand.state.issues[1].user.login, 'github-actions[bot]');
    assert.match(stand.state.issues[1].body, /commit it doesn't name/);
    // when site recovers, only the bot's own issue is closed
    stand.state.commit = 'new-commit';
    assert.equal(await run(options(stand, 'new-commit', { last: true })), true);
    assert.equal(stand.state.issues[0].state, 'open');
    assert.equal(stand.state.issues[1].state, 'closed');
  } finally {
    stand.close();
  }
});

const workflow = name => readFileSync(new URL(`../workflows/${name}.yml`, import.meta.url), 'utf8');

test('the workflow builds the site from what Warm CI caches keeps, by the same names', () => {
  const steps = text => text.split(/\n {6}- /).filter(step => step.startsWith('uses: actions/cache/'));
  const keyOf = step => /^ +key: (.+)$/m.exec(step)[1];
  const taken = steps(workflow('live-site'));
  const kept = steps(workflow('cache')).filter(step => step.startsWith('uses: actions/cache/save@')).map(keyOf);
  assert.deepEqual(taken.map(step => /^ +path: (.+)$/m.exec(step)[1]), ['.dreamports/c/modules/', '.dreamports/c/stack/', '.dreamports/c/objects/']);
  for (const step of taken) {
    assert.ok(step.startsWith('uses: actions/cache/restore@'), 'it only takes them');
    assert.ok(kept.includes(keyOf(step)), `Warm CI caches keeps nothing by the name ${keyOf(step)}`);
  }
});

test("the workflow may read pull requests, which the site's credits and steps come from", () => {
  const [, allowed] = /^permissions:\n((?: {2}.*\n)+)/m.exec(workflow('live-site'));
  assert.match(allowed, /^ {2}pull-requests: read$/m);
});

test('an update is never stopped by the one after it, builds main as it is by then, and only goes live once built', () => {
  const live = workflow('live-site');
  assert.match(live, /^concurrency:\n {2}group: live-site\n {2}cancel-in-progress: false$/m);
  assert.match(live, /^ {10}ref: main$/m);
  const [build] = /- name: Build main\n[^]*?run: npm run build\n/.exec(live);
  assert.match(build, /^ {8}id: build$/m);
  assert.match(live, /- name: Put it live\n {8}if: \$\{\{ steps\.build\.outcome == 'success' \}\}\n/);
});

test('a change to a game\'s tasks starts the workflow, which may see when it was, and so does the bot\'s merge', () => {
  const started = /^ {8}run: gh workflow run live-site\.yml --repo "\$GITHUB_REPOSITORY" --ref main$/m;
  assert.match(workflow('make-pages'), started);
  assert.match(workflow('make-pages'), /^ {6}actions: write$/m);
  assert.match(workflow('live-site'), /^ {2}actions: read$/m);
  // GitHub starts no run for a merge that a job makes, so the job starts this one, and it's allowed to
  const [act] = /\n {2}act:\n[^]*$/.exec(workflow('first-entry'));
  assert.match(act, /^ {6}actions: write$/m);
  assert.match(act.split('node .github/first-entry/act.mjs')[1], started);
});
