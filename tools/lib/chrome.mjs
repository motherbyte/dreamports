// Chrome (or another Chromium browser) on the contributor's computer, opened with a profile folder of its own in
// .dreamports/ and driven over the DevTools protocol: headless for prove, in a window for play.

import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';

const wait = ms => new Promise(resolve => setTimeout(resolve, ms));

// whether any process of the browser with this profile is still running: its helpers have the folder in their command lines too
const running = profile => spawnSync('ps', ['-Awwo', 'args='], { encoding: 'utf8' }).stdout?.replaceAll('\n', ' ').includes(`--user-data-dir=${profile} `);

// the browser left behind by a run that was stopped partway, on Windows, where nothing else can find it. Its command
// line has the profile's folder as the tools gave it, or in quotes, as a browser that started itself again writes it
const stopBrowserOf = profile => spawnSync(join(process.env.SystemRoot ?? 'C:\\Windows', 'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe'), ['-NoProfile', '-Command',
  '$of = "--user-data-dir=`"?" + [regex]::Escape($env:DREAMPORTS_PROFILE) + "(`"| |$)"; Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -and $_.CommandLine -match $of } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }'],
{ env: { ...process.env, DREAMPORTS_PROFILE: profile }, stdio: 'ignore' });

// one nobody sees, left behind the same way elsewhere: it would go on working for nobody, and each close would wait for it.
// A profile belongs to one folder's copy of one tool, and two runs of that can't share it anyway
const stopUnseenBrowserOf = profile => {
  for (const line of spawnSync('ps', ['-Awwo', 'pid=,args='], { encoding: 'utf8' }).stdout?.split('\n') ?? []) {
    if (!line.includes(`--user-data-dir=${profile} `)) continue;
    try {
      process.kill(parseInt(line), 'SIGKILL');
    } catch {
      // gone already
    }
  }
};

// a browser that has just quit can hold files in its profile for a moment, which Windows won't delete, and one left
// behind by a run that was stopped partway holds them until it's stopped
export async function emptied(profile) {
  for (let tries = 100; ; tries--) {
    try {
      return rmSync(profile, { recursive: true, force: true });
    } catch (error) {
      if (!tries) throw error;
      if (tries === 50 && process.platform === 'win32') stopBrowserOf(profile);
      await wait(100);
    }
  }
}

/** The browser to use: $CHROME, or Chrome, Chromium or Edge where they usually are. */
export function findChrome() {
  if (process.env.CHROME) return process.env.CHROME;
  const names = ['google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser', 'microsoft-edge'];
  if (process.platform !== 'win32') {
    for (const name of names) {
      const found = spawnSync('which', [name], { encoding: 'utf8' });
      if (found.status === 0 && found.stdout.trim()) return found.stdout.trim();
    }
  }
  const paths = {
    darwin: ['/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', '/Applications/Chromium.app/Contents/MacOS/Chromium', '/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge'],
    win32: [process.env.PROGRAMFILES, process.env['PROGRAMFILES(X86)'], process.env.LOCALAPPDATA].filter(Boolean).flatMap(root => [
      join(root, 'Google', 'Chrome', 'Application', 'chrome.exe'), join(root, 'Microsoft', 'Edge', 'Application', 'msedge.exe'),
    ]),
  }[process.platform] ?? [];
  const found = paths.find(p => existsSync(p));
  if (found) return found;
  throw new Error('No Chrome, Chromium or Edge found. Install Chrome, or set CHROME to the browser\'s program.');
}

// keeps the computer's controllers away from the page, so only the recorded buttons play
const NO_CONTROLLERS = `Object.defineProperty(Navigator.prototype, 'getGamepads', { value: () => [] });
  for (const type of ['gamepadconnected', 'gamepaddisconnected']) addEventListener(type, e => e.stopImmediatePropagation(), true);`;

// Nothing it would fetch for itself, in a window or not (--optimize-for-size: the page's memory falls by more than a third,
// and a frame takes no longer)
const QUIET = ['--js-flags=--optimize-for-size', '--disable-extensions', '--disable-component-update', '--disable-background-networking', '--disable-sync', '--no-pings', '--disable-default-apps',
  '--disable-domain-reliability', '--disable-client-side-phishing-detection', '--disable-breakpad', '--metrics-recording-only',
  '--disable-features=Translate,OptimizationHints,MediaRouter,DialMediaRouteProvider,CertificateTransparencyComponentUpdater,AutofillServerCommunication'];
// A browser nobody sees needs no graphics chip. A window keeps it, as a person sees it stutter without: drawing it on the
// processor saves little power, and it was 5 times as often late. Graphics in the browser's own process (--in-process-gpu)
// would save 18 MB, and end the browser wherever they can't start, such as on GitHub's machines or with a dead DISPLAY
// Several pages can play at once (prove), and the browser slows the timers of every page but the one in front, which
// would hold back a game that waits on one, so no page is treated as being behind
// `DRAWS` lets a page with no window draw in WebGL, by the processor, the same on every computer
// Block all outbound network resolution in headless proof runs so untrusted game JS cannot exfiltrate local ROMs or files
const DRAWS = ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'];
const UNSEEN = ['--headless=new', '--hide-scrollbars', '--mute-audio', '--disable-gpu', '--window-size=320,240',
  '--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1',
  '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows', ...QUIET];

/**
 * Opens the browser. `profile` is its own folder, emptied first when `fresh`. Resolves to a page to drive:
 * { send, evaluate, listen, once, errors, closed, close }, with `another()`, which closes this page and resolves to a new one
 * with nothing of its own saved, in the same browser, so the next recording needn't start a browser again, and
 * `port`, which `joinChrome` takes to open more pages in it. `close()` ends the browser, with every page.
 */
export async function openChrome({ profile, headless = true, fresh = true, controllers = !headless, webgl = false }) {
  if (headless) stopUnseenBrowserOf(profile);
  if (fresh) await emptied(profile);
  mkdirSync(profile, { recursive: true });
  const portFile = join(profile, 'DevToolsActivePort');
  rmSync(portFile, { force: true });
  const args = [
    `--user-data-dir=${profile}`, '--remote-debugging-port=0', '--no-first-run', '--no-default-browser-check',
    '--autoplay-policy=no-user-gesture-required',
    ...(headless ? webgl ? [...UNSEEN.filter(flag => flag !== '--disable-gpu'), ...DRAWS] : UNSEEN : QUIET),
    'about:blank',
  ];
  // a window a person plays in is one to see, which the tools ask for nothing else to be on Windows (no-windows.mjs)
  const chrome = spawn(findChrome(), args, { stdio: 'ignore', windowsHide: headless });
  // a tool that's stopped, or ends on an error, takes with it a browser nobody could close by hand
  if (headless) {
    process.once('exit', () => chrome.kill('SIGKILL'));
    for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.once(signal, () => process.exit(1));
  }
  try {
    return await drive(chrome, portFile, profile, headless, controllers);
  } catch (error) {
    // nothing else would close it, and the tools wouldn't end while it's open
    chrome.kill();
    throw error;
  }
}

// how long a browser handed over to another process has to show its port, once the program started has ended
const HANDED_OVER = 15000;

async function drive(chrome, portFile, profile, headless, controllers) {
  let over = false, left = null, started = false, port, end;
  const exited = new Promise(resolve => {
    end = () => {
      over = true;
      resolve();
    };
  });
  // On Windows the program started can hand the browser over to another process of it and end at once, cleanly
  // (#1779). So its clean end before the browser is up isn't the browser's: the browser is then known by its profile
  // and by its own connection, below. Any other end is the browser's
  chrome.once('exit', code => {
    if (process.platform === 'win32' && code === 0 && !started) left = Date.now();
    else end();
  });
  // a browser handed over shows its port within moments, and one that ended instead never does
  const ended = () => over || (left !== null && !port && Date.now() - left > HANDED_OVER);
  // a browser's first start on a computer can be slow, and one that has ended won't start any more
  const giveUp = Date.now() + 120000;
  while (Date.now() < giveUp && !ended() && !port) {
    try {
      // it holds its port on the first line, and the file's done once there's a second
      const [first, second] = readFileSync(portFile, 'utf8').split('\n');
      if (second !== undefined) port = first;
    } catch {
      // not there yet, or on Windows still being written
    }
    if (!port) await wait(100);
  }
  if (!port) {
    // a window needs a screen, which a terminal on a server or in an old WSL doesn't have
    const noScreen = !headless && process.platform === 'linux' && !process.env.DISPLAY && !process.env.WAYLAND_DISPLAY;
    throw new Error(noScreen ? 'The browser\'s window can\'t open, since this terminal has no screen to show it on. In WSL on Windows, run wsl --update in a Windows terminal, then open WSL again.' : 'The browser didn\'t start.');
  }
  let target;
  while (Date.now() < giveUp && !ended() && !target) {
    try {
      target = (await (await fetch(`http://127.0.0.1:${port}/json/list`, { headers: { connection: 'close' } })).json()).find(t => t.type === 'page');
    } catch {
      // not answering yet
    }
    if (!target) await wait(100);
  }
  started = true;
  // a browser handed over: it has ended when its own connection closes, and only its profile finds it to stop it
  let whole = null;
  if (left !== null) {
    try {
      if (!target) throw new Error('no page');
      whole = await connect((await (await fetch(`http://127.0.0.1:${port}/json/version`, { headers: { connection: 'close' } })).json()).webSocketDebuggerUrl);
    } catch {
      stopBrowserOf(profile);
      throw new Error('The browser didn\'t start.');
    }
    whole.closed.then(end);
    // a tool that's stopped, or ends on an error, takes it too, as it does the browser it started itself
    if (headless) process.once('exit', () => over || stopBrowserOf(profile));
  }
  if (!target) throw new Error('The browser didn\'t start.');
  // closing any of its pages ends the browser, which is asked through the page opened last
  let last = null;
  const close = async () => {
    await Promise.race([last.send('Browser.close').catch(() => {}), wait(3000)]);
    last.disconnect();
    chrome.kill();
    await Promise.race([exited, wait(5000)]);
    if (whole) {
      whole.disconnect();
      stopBrowserOf(profile);
    }
    // its helpers outlive it for a moment, and the network service writes to the profile as it quits, so the folder
    // can't be emptied for the next browser until they've gone
    for (let i = 0; i < 100 && running(profile); i++) await wait(50);
  };
  const { page } = pagesOf(port, { controllers, close, exited, opened: me => { last = me; } });
  return page(await connect(target.webSocketDebuggerUrl), { targetId: target.id });
}

// The pages of the browser listening on `port`, each in a context of its own with nothing saved, but for the one a
// browser opens with: { page, another }. `close` is what closing one does, and `exited` resolves when the browser ends.
function pagesOf(port, { controllers, close, exited, opened = () => {} }) {
  const another = async old => {
    const socket = await connect((await (await fetch(`http://127.0.0.1:${port}/json/version`, { headers: { connection: 'close' } })).json()).webSocketDebuggerUrl);
    try {
      if (old?.context) await socket.send('Target.disposeBrowserContext', { browserContextId: old.context });
      const { browserContextId } = await socket.send('Target.createBrowserContext');
      const { targetId } = await socket.send('Target.createTarget', { url: 'about:blank', browserContextId });
      // the browser's first page goes only once there's another, as a browser with no page may end
      if (old && !old.context) await socket.send('Target.closeTarget', { targetId: old.targetId });
      old?.disconnect();
      return await page(await connect(`ws://127.0.0.1:${port}/devtools/page/${targetId}`), { targetId, context: browserContextId });
    } finally {
      socket.disconnect();
    }
  };
  const page = async (driver, ids) => {
    const me = { ...driver, ...ids, port, closed: Promise.race([driver.closed, exited]), another: () => another(me) };
    me.close = close ?? (() => me.disconnect());
    await driver.send('Page.enable');
    // what go() waits on
    await driver.send('Page.setLifecycleEventsEnabled', { enabled: true });
    await driver.send('Runtime.enable');
    await driver.send('DOM.enable');
    if (!controllers) await driver.send('Page.addScriptToEvaluateOnNewDocument', { source: NO_CONTROLLERS });
    opened(me);
    return me;
  };
  return { page, another };
}

/**
 * Opens one more page in a browser `openChrome` started, the one whose page has this `port`, beside the pages it has:
 * a page like openChrome's, in a context of its own, whose `close()` leaves the browser open. It's how several
 * recordings play at once, each from a thread of its own (prove.mjs).
 */
export const joinChrome = port => pagesOf(port, { controllers: false, exited: new Promise(() => {}) }).another(null);

/** Talks to a page or the browser over the DevTools protocol. */
export async function connect(url) {
  const socket = new WebSocket(url);
  await new Promise((resolve, reject) => {
    socket.addEventListener('open', resolve, { once: true });
    socket.addEventListener('error', reject, { once: true });
  });
  let id = 0;
  const pending = new Map(), listeners = new Set(), errors = [];
  const closed = new Promise(resolve => socket.addEventListener('close', resolve, { once: true }));
  socket.addEventListener('message', ({ data }) => {
    const message = JSON.parse(data);
    if (message.id && pending.has(message.id)) {
      const { resolve, reject } = pending.get(message.id);
      pending.delete(message.id);
      if (message.error) reject(new Error(message.error.message));
      else resolve(message.result);
      return;
    }
    const p = message.params;
    if (message.method === 'Runtime.exceptionThrown') errors.push(p.exceptionDetails.exception?.description ?? p.exceptionDetails.text);
    if (message.method === 'Runtime.consoleAPICalled' && p.type === 'error') errors.push(p.args.map(a => a.value ?? a.description).join(' '));
    for (const listener of [...listeners]) listener(message);
  });
  closed.then(() => {
    for (const { reject } of pending.values()) reject(new Error('The browser closed.'));
    pending.clear();
  });
  const send = (method, params = {}) => new Promise((resolve, reject) => {
    if (socket.readyState !== WebSocket.OPEN) return reject(new Error('The browser closed.'));
    pending.set(++id, { resolve, reject });
    socket.send(JSON.stringify({ id, method, params }));
  });
  // calls `heard` with each event of a kind, until what it returns is called
  const listen = (method, heard) => {
    const listener = message => {
      if (message.method === method) heard(message.params);
    };
    listeners.add(listener);
    return () => listeners.delete(listener);
  };
  const once = method => new Promise(resolve => {
    const stop = listen(method, params => {
      stop();
      resolve(params);
    });
  });
  const evaluate = async expression => {
    const result = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (result.exceptionDetails) throw new Error(result.exceptionDetails.exception?.description ?? result.exceptionDetails.text);
    return result.result.value;
  };
  return { send, evaluate, listen, once, errors, closed, disconnect: () => socket.close() };
}

/** Goes to an address and waits for the page to load. The page before can still be loading, and finish first, and
 *  Page.loadEventFired doesn't say whose load it is, so each page is known by its loader, which Chrome names (#2715). */
export async function go(page, url) {
  const early = [];
  let hear = event => early.push(event);
  const stop = page.listen('Page.lifecycleEvent', event => hear(event));
  try {
    const { frameId, loaderId, errorText } = await page.send('Page.navigate', { url });
    if (errorText) throw new Error(`The browser couldn't open ${url}: ${errorText}.`);
    // a place in the page that's already there, whose address ends in #place: nothing loads
    if (!loaderId) return;
    // the page asked for, and any it sends the browser on to before it has loaded itself
    const begun = new Set();
    const isLoaded = event => {
      if (event.frameId !== frameId) return false;
      if (event.name === 'init' && (event.loaderId === loaderId || begun.size)) begun.add(event.loaderId);
      return event.name === 'load' && begun.has(event.loaderId);
    };
    if (early.some(isLoaded)) return;
    await new Promise(resolve => {
      hear = event => {
        if (isLoaded(event)) resolve();
      };
    });
  } finally {
    stop();
  }
}

/** Waits until an expression in the page is true, polling fast at first so ready pages don't stall 100ms per check. */
export async function until(page, expression, what, limit = 60000) {
  const start = Date.now();
  let delay = 10;
  while (!(await page.evaluate(expression))) {
    if (Date.now() - start > limit) throw new Error(`Timed out waiting for ${what}.`);
    await wait(delay);
    if (delay < 80) delay = Math.min(80, delay * 2);
  }
}

/** Gives a file to the first file input that matches a selector, as if the contributor picked it, or several at once
 *  when `path` is a list, as a .cue is chosen with its tracks. */
export async function giveFile(page, selector, path) {
  const { root } = await page.send('DOM.getDocument', { depth: -1 });
  const { nodeId } = await page.send('DOM.querySelector', { nodeId: root.nodeId, selector });
  if (!nodeId) throw new Error(`The page has no ${selector}.`);
  await page.send('DOM.setFileInputFiles', { nodeId, files: [path].flat() });
}
