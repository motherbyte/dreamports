// Sends a launcher's report (src/pages/report.astro, docs/REPORTS.md). The launcher has no browser to run Turnstile's
// check in, so for a player who isn't signed in it opens theirs here, with the report inside the page (worker/index.ts,
// reportPage). It was sent with a press in the launcher, so there's nothing more to press: the check runs out of sight
// and the report goes, unless the check has something to ask, or it didn't go through and can be tried again.

import { REASONS } from '../../kit/gba/report.js';

interface Handed {
  report?: { reason: keyof typeof REASONS };
  error?: string;
}
interface Ending {
  title: string;
  more: string;
  again?: boolean;
}
interface Turnstile {
  render(place: HTMLElement, options: Record<string, unknown>): string;
  remove(id: string): void;
}

const TURNSTILE = 'https://challenges.cloudflare.com/turnstile/v0/api.js?render=explicit';
// how long the check has to say something, before it asks the player anything
const CHECK_MS = 30_000;
const KEPT = 'The launcher kept a copy.';

const part = <T extends HTMLElement>(name: string) => document.querySelector<T>(`[data-report-${name}]`)!;
const head = part('head'), more = part('more'), check = part('check'), again = part<HTMLButtonElement>('again');

function say(title: string, words: string) {
  head.textContent = title;
  more.textContent = words;
}

const failed = (why: string, retry = true): Ending => ({ title: 'It didn’t go through', more: `${why} ${KEPT}`, again: retry });

let loading: Promise<Turnstile> | null = null;
const turnstile = () => (loading ??= new Promise((resolve, reject) => {
  const script = Object.assign(document.createElement('script'), { src: TURNSTILE, async: true });
  script.onload = () => resolve((globalThis as unknown as { turnstile: Turnstile }).turnstile);
  script.onerror = () => {
    loading = null;
    script.remove();
    reject(new Error('Turnstile didn’t load'));
  };
  document.head.append(script);
}));

/** Turnstile's word that a person is sending, good for one report, or null when it doesn't give one. */
async function checked(sitekey: string): Promise<string | null> {
  let api: Turnstile;
  try {
    api = await turnstile();
  } catch {
    return null;
  }
  return new Promise((resolve) => {
    let id: string | undefined;
    const end = (word: string | null) => {
      clearTimeout(limit);
      try {
        if (id !== undefined) api.remove(id);
      } catch {
        // gone already
      }
      resolve(word);
    };
    const limit = setTimeout(() => end(null), CHECK_MS);
    id = api.render(check, {
      sitekey,
      appearance: 'interaction-only',
      callback: (word: string) => end(word),
      'error-callback': () => {
        end(null);
        return true;
      },
      // it has to ask: its box shows under the words, for as long as the player takes
      'before-interactive-callback': () => {
        clearTimeout(limit);
        say('One quick check first', 'Tick the box below and your report goes.');
      },
    });
  });
}

async function deliver(report: object): Promise<Ending> {
  const reached = 'The connection dropped.';
  let site: { sitekey: string | null; open: boolean };
  try {
    site = await (await fetch('/api/reports/open', { cache: 'no-store' })).json();
  } catch {
    return failed(reached);
  }
  if (!site.open) return failed('We’ve had all the reports we can take today. Try again tomorrow.', false);
  const token = site.sitekey ? await checked(site.sitekey) : '';
  if (token === null) return failed('The check that keeps robots out didn’t pass.');
  try {
    const answer = await fetch('/api/reports', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ report, token }) });
    if (answer.ok) return { title: 'Report sent', more: 'Thank you. We’ll play it again to find what went wrong. You can close this page.' };
    const { error } = (await answer.json().catch(() => ({}))) as { error?: string };
    // what isn't a report won't be one another time
    return failed(error ?? 'The site couldn’t take it.', answer.status !== 400 && answer.status !== 413);
  } catch {
    return failed(reached);
  }
}

const { report, error }: Handed = JSON.parse(document.getElementById('dp-report')?.textContent ?? '{}');

async function go() {
  if (!report) return;
  again.hidden = true;
  say('Sending your report', `You told us: ${REASONS[report.reason].toLowerCase()}.`);
  const ended = await deliver(report);
  say(ended.title, ended.more);
  again.hidden = !ended.again;
  if (ended.again) again.focus({ preventScroll: true });
}

if (report) {
  again.addEventListener('click', () => void go());
  void go();
} else if (error) {
  say('It didn’t go through', error);
} else {
  say('Nothing to send', 'When a game goes wrong, choose Report a problem in it, or Report in the launcher.');
}
