// The settings every Game Boy Advance Dreamport starts with, made from its layout of keys and buttons alone: the
// settings button in the top-left corner, as on dreamports.net, and the sheet it opens over the game (sheet.js),
// with the way back to the game, the controls (controls-view.js), which list every key and controller button the
// layout gives, the console's button each presses, and what it does where the game says, and the way out of the
// game (quit-view.js), and Report a problem (report-view.js), which sends the presses of the visit when something
// looked wrong. H, or View + Menu on a controller, opens and closes them too, and while they're open the game
// waits. With the controller drawn on touch screens (touch.js), they have its Button opacity too. A game with
// settings of its own writes them in its page and makes the sheet itself, as Sonic Advance Dreamport does.

import { holdClocks } from '../clock.js';
import { createSheet } from './sheet.js';
import { createControlsView, SETTINGS_CONTROLS } from './controls-view.js';
import { createQuitView } from './quit-view.js';
import { createReportView, reportRow } from './report-view.js';

const pixels = (w, h, d) => `<svg viewBox="0 0 ${w} ${h}" shape-rendering="crispEdges" aria-hidden="true"><path d="${d}"/></svg>`;
const SLIDERS = pixels(9, 9, 'M0 1h9v1H0zM5 0h2v3H5zM0 4h9v1H0zM1 3h2v3H1zM0 7h9v1H0zM4 6h2v3H4z');
const PAUSED = pixels(7, 9, 'M0 0h2v9H0zM5 0h2v9H5z');
const PLAY = pixels(4, 7, 'M0 0h1v7H0zM1 1h1v5H1zM2 2h1v3H2zM3 3h1v1H3z');
const PAD = '<svg viewBox="0 0 9 9" shape-rendering="crispEdges" aria-hidden="true"><path fill-rule="evenodd" d="M0 1h9v7H0zM1 2v5h7V2z"/><path d="M2 3h1v1H2zM4 3h1v1H4zM6 3h1v1H6zM3 5h3v1H3z"/></svg>';
const CHEVRON = pixels(3, 5, 'M0 0h1v1h1v1h1v1H2v1H1v1H0z');
const LEAVE = pixels(9, 9, 'M4 1h1v1H4zM3 2h1v1H3zM2 3h1v1H2zM1 4h7v1H1zM2 5h1v1H2zM3 6h1v1H3zM4 7h1v1H4z');

/**
 * Adds the settings to `stage`, the game's part of the page, for the player whose buttons `input` reads
 * (input.js): `what` says what a button does, by its name in the layout, and `dpad` what the d-pad does, and `note`
 * goes under the controls. `touch`, the controller drawn on touch screens (touch.js), adds how solid its buttons are.
 * `extras` adds a switch for each of the game's extras, as Sonic Advance Dreamport's own settings have them: { label,
 * hint, key, get(), set(on), needs() }, `key` being the key that switches it in the game and `needs` the copy it still
 * needs, if any, which the switch then asks for. Returns the sheet (sheet.js), whose showExtras() shows them as they are.
 */
export function createSettings(stage, input, { what = {}, note = '', touch = null, extras = [] }) {
  stage.insertAdjacentHTML('beforeend', `
    <button type="button" class="settings-open" aria-label="Settings" aria-controls="sheet-wrap" aria-expanded="false">${SLIDERS}</button>
    <div class="sheet-wrap" id="sheet-wrap" hidden>
      <div class="sheet-veil"></div>
      <div class="sheet" role="dialog" aria-modal="true" aria-labelledby="settings-title">
        <section class="view" aria-labelledby="settings-title">
          <header class="sheet-head">
            <div class="sheet-title"><h2 id="settings-title">Settings</h2></div>
            <span class="sheet-paused">${PAUSED}Paused</span>
          </header>
          <div class="sheet-body settings-body single">
            <div class="settings-col sheet-rise">
              <button type="button" class="resume" data-close>${PLAY}Back to the game</button>
              <button type="button" class="quit" data-quit>${LEAVE}Quit the game</button>
              <ul class="rows">
                <li><button type="button" class="row" data-controls>
                  ${PAD}
                  <span class="row-text">Controls</span>
                  ${CHEVRON.replace('<svg', '<svg class="chev"')}
                </button></li>
                ${input.session ? reportRow() : ''}
                ${touch ? `<li class="opacity-row"><label class="row" for="button-opacity">
                  <span class="row-text">Button opacity<span class="row-hint">The buttons drawn around the game</span></span>
                  <input type="range" id="button-opacity">
                </label></li>` : ''}
              </ul>
              ${extras.length ? `<p class="settings-label">Extras</p>
              <ul class="rows">${extras.map((e, i) => `
                <li><button type="button" class="row" role="switch" data-extra="${i}" aria-checked="false">
                  <span class="row-text">${escapeText(e.label)}<span class="row-hint">${escapeText(e.hint)}</span></span>
                  <span class="row-end">${e.key ? `<kbd class="key">${escapeText(e.key)}</kbd>` : ''}<span class="track" aria-hidden="true"></span></span>
                </button></li>`).join('')}
              </ul>` : ''}
            </div>
          </div>
          <footer class="sheet-foot" aria-hidden="true"></footer>
        </section>
      </div>
    </div>`);
  const button = stage.querySelector('.settings-open'), wrap = stage.querySelector('.sheet-wrap');
  const settings = wrap.querySelector('.view');

  // while they're open the game waits: its clocks hold (clock.js) and what was held is let go, so it goes on from
  // the same frame once they close, and its keys wait too, so the settings take them
  let keysWere = false;
  function hold(on) {
    holdClocks(on);
    input.release();
    if (on) { keysWere = input.enabled; input.enabled = false; } else input.enabled = keysWere;
  }
  const sheet = createSheet(stage, wrap, {
    onOpen() { button.setAttribute('aria-expanded', 'true'); hold(true); },
    onClose() { button.setAttribute('aria-expanded', 'false'); hold(false); if (!stage.hidden) stage.querySelector('canvas')?.focus(); },
    canOpen: () => !stage.hidden,
  });
  sheet.view('settings', { el: settings, first: () => settings.querySelector('.resume') });
  createControlsView(sheet, { controls: [layoutControls(input.layout, what), SETTINGS_CONTROLS], note });
  settings.querySelector('[data-controls]').addEventListener('click', () => sheet.go('controls'));
  createQuitView(sheet);
  settings.querySelector('[data-quit]').addEventListener('click', () => sheet.go('quit'));
  if (touch) touch.bindSlider(settings.querySelector('#button-opacity'));
  if (input.session) createReportView(sheet, settings, input);
  // the extras' switches: on or off as the game has them, and the copy one still needs in place of its hint
  const switches = [...settings.querySelectorAll('[data-extra]')];
  sheet.showExtras = () => switches.forEach((row, i) => {
    const needs = extras[i].needs?.() ?? null;
    row.setAttribute('aria-checked', String(Boolean(extras[i].get())));
    row.querySelector('.row-hint').textContent = needs ? `Needs your ${needs} ROM` : extras[i].hint;
    row.toggleAttribute('data-file', Boolean(needs));
  });
  switches.forEach((row, i) => row.addEventListener('click', () => { extras[i].set(!extras[i].get()); sheet.showExtras(); }));
  sheet.showExtras();
  // a finger opens them as it lifts, so iOS doesn't bring up its magnifier on one held down; the mouse and the
  // keyboard click
  let tappedAt = -Infinity;
  button.addEventListener('pointerup', e => {
    if (e.pointerType !== 'touch') return;
    tappedAt = e.timeStamp;
    sheet.open();
  });
  button.addEventListener('click', e => { if (e.timeStamp - tappedAt > 800) sheet.open(); });
  addEventListener('keydown', e => {
    if (e.code !== 'KeyH' || stage.hidden || e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
    if (sheet.isOpen) sheet.close(); else sheet.open();
  });
  return sheet;
}

// text as it goes in the page
const escapeText = text => String(text).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

// a key as the settings name it, by its KeyboardEvent.code
const ARROWS = { ArrowUp: '↑', ArrowDown: '↓', ArrowLeft: '←', ArrowRight: '→' };
const KEYS = {
  Space: 'Space', Enter: 'Enter', NumpadEnter: 'Enter', Backspace: 'Backspace', Escape: 'Esc', Tab: 'Tab',
  ShiftLeft: 'Shift', ShiftRight: 'Shift', ControlLeft: 'Ctrl', ControlRight: 'Ctrl', AltLeft: 'Alt', AltRight: 'Alt',
  Comma: ',', Period: '.', Slash: '/', Semicolon: ';', Quote: "'", BracketLeft: '[', BracketRight: ']', Minus: '-',
  Equal: '=', Backquote: '`', Backslash: '\\',
};
const keyName = code => ARROWS[code] ?? KEYS[code] ?? code.replace(/^(Key|Digit)/, '').replace(/^Numpad/, 'Num ');
// a controller's button as the settings name it, by its number in the standard layout
const PAD_NAMES = ['A', 'B', 'X', 'Y', 'LB', 'RB', 'LT', 'RT', 'View', 'Menu', 'L stick', 'R stick', '↑', '↓', '←', '→'];
// the console's buttons, by their names in input.js's KEY
const CONSOLE = {
  A: 'A button', B: 'B button', L: 'L button', R: 'R button', START: 'Start', SELECT: 'Select',
  UP: 'd-pad up', DOWN: 'd-pad down', LEFT: 'd-pad left', RIGHT: 'd-pad right',
};
// another console's button, by its name in kit/consoles.js: Start, Cross button, C up button, stick, left
const consoleButton = name => CONSOLE[name]
  ?? (name.startsWith('STICK_') ? `stick, ${name.slice(6).toLowerCase()}` : `${name[0]}${name.slice(1).toLowerCase().replaceAll('_', ' ')} button`);
const DIRECTIONS = ['up', 'down', 'left', 'right'];

/**
 * The game's buttons as a kind of control for the controls view (controls-view.js), from its `layout` (input.js):
 * each with the keys and the controller's buttons that press it, and what it does, as `what` says by its name, or
 * else the console's button it presses. The d-pad is one row while the arrow keys and the controller's d-pad press
 * it, which the left stick does too, and `what.dpad` says what it does.
 */
export function layoutControls(layout, what = {}) {
  const keysOf = button => Object.entries(layout.keys)
    .filter(([, b]) => (Array.isArray(b) ? b.includes(button) : b === button)).map(([code]) => keyName(code));
  const padOf = button => (layout.pad[button] ?? []).map(i => PAD_NAMES[i] ?? `Button ${i}`);
  // the console's name for each of the game's buttons: a Game Boy Advance game's in `gba`, another console's in `console`
  const named = layout.gba ?? layout.console;
  const dpad = DIRECTIONS.every((b, i) => named?.[b] === b.toUpperCase() && keysOf(b).join() === '↑↓←→'[i]
    && padOf(b).join() === PAD_NAMES[12 + i]);
  const rows = [];
  for (const b of layout.buttons) {
    if (dpad && DIRECTIONS.includes(b)) {
      if (!rows.some(r => r.dpad)) rows.push({ dpad: true, keys: ['↑↓←→'], pad: ['D-pad', 'L stick'], what: what.dpad ?? "The console's d-pad" });
      continue;
    }
    const name = named?.[b];
    rows.push({ keys: keysOf(b), pad: padOf(b), what: what[b] ?? (name ? `The console's ${consoleButton(name)}` : b) });
  }
  return { name: 'Buttons', rows };
}
