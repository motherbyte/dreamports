// Opens the launcher over a page of the site (src/components/Launcher.astro). Where it can't run, the page's own text
// shows, as it does with no JavaScript.
//
// SPDX-License-Identifier: MIT

import { startLauncher } from './start.js';

const root = document.documentElement, canvas = document.getElementById('launcher');
// a box in the text under the launcher takes the keys as the page opens (autofocus), before or after the launcher shows:
// they're the launcher's
const keysToLauncher = () => document.activeElement?.matches('.launcher [autofocus]') && document.activeElement.blur();
addEventListener('focusin', event => root.classList.contains('is-launcher') && event.target.matches?.('.launcher [autofocus]') && event.target.blur());
const shown = () => root.classList.add('is-shown');

try {
  keysToLauncher();
  await startLauncher({ canvas, shown });
  // the player quit: the browser closes the window when it's one it opened for the site, such as an app's. Any other
  // starts over, at the menu
  window.close();
  setTimeout(() => location.assign('/'), 300);
} catch (error) {
  console.error(error);
  root.classList.remove('is-launcher', 'is-shown');
  // and a game's own page is then the way to play it (public/to-launcher.js)
  try { sessionStorage.setItem('dreamports:plain', '1'); } catch { /* storage blocked */ }
}
