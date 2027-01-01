// Runs before the page is drawn, so a saved look never flashes the other one first.
// The page follows the device's light or dark setting until the visitor picks one.
(() => {
  const dataEl = document.getElementById('dp-boot');
  if (!dataEl) return;
  let config;
  try {
    config = JSON.parse(dataEl.textContent || '{}');
  } catch {
    return;
  }
  const { poses = [], colours = [], links = [], iconsAt = '', param = '' } = config;
  const root = document.documentElement;
  if (root.hasAttribute('data-launcher')) {
    // how an account's own page and the apps come back to a profile, whose page is the account's now (#3090)
    if (location.pathname === '/profile/' && location.search) {
      location.replace(`/account/${location.search}${location.hash}`);
      return;
    }
    // the launcher shows over the page's text (src/components/Launcher.astro), where the browser can run it
    if (typeof WebAssembly === 'object' && typeof WebGL2RenderingContext === 'function') root.classList.add('is-launcher');
  } else root.classList.add('js');
  // opened from the Home Screen, the site is an app, where even the text of its cards doesn't select
  if (navigator.standalone === true || matchMedia('(display-mode: standalone)').matches) root.classList.add('app');
  root.dataset.input = matchMedia('(pointer: coarse)').matches ? 'touch' : 'keys';
  let theme = null;
  let motion = null;
  try {
    theme = localStorage.getItem('dreamports:theme');
    motion = localStorage.getItem('dreamports:motion');
  } catch {}
  if (theme === 'light' || theme === 'dark') {
    root.dataset.theme = theme;
    for (const meta of document.querySelectorAll('meta[name="theme-color"]')) {
      meta.setAttribute('content', theme === 'dark' ? '#050a24' : '#ffffff');
    }
  }
  const calm = motion === 'calm' || (motion !== 'full' && matchMedia('(prefers-reduced-motion: reduce)').matches);
  root.dataset.motion = calm ? 'calm' : 'full';
  // the Dreamports row leaves out the early Dreamports, without enough of their code ported, from the first
  // frame, unless Settings show them: the choice keeps its name from before #2038, unfinished
  let early = null;
  try {
    early = localStorage.getItem('dreamports:unfinished');
  } catch {}
  if (early !== 'show') root.dataset.early = 'hide';
  // the logo a player picked in Settings: its colour is here from the first frame, and its pose keeps the
  // logo unseen until it is drawn in (src/scripts/mark.ts)
  let pose = null;
  let colour = null;
  try {
    pose = localStorage.getItem('dreamports:logo-pose');
    colour = localStorage.getItem('dreamports:logo-colour');
  } catch {}
  // an address can carry a logo, as the one an app on the Home Screen opens at does (src/lib/mark-links.ts). It
  // is taken only when the browser keeps none, kept as a pick in Settings is, and dropped from the address
  const url = new URL(location.href);
  if (param && url.searchParams.has(param)) {
    const [carriedPose, carriedColour, more] = (url.searchParams.get(param) || '').split('-');
    if (pose === null && colour === null && more === undefined && poses.includes(carriedPose) && colours.includes(carriedColour)) {
      pose = carriedPose;
      colour = carriedColour;
      try {
        localStorage.setItem('dreamports:logo-pose', pose);
        localStorage.setItem('dreamports:logo-colour', colour);
      } catch {}
    }
    url.searchParams.delete(param);
    history.replaceState(history.state, '', url);
  }
  // `poses` and `colours` start with the site's own (src/lib/mark.ts), which the page already is
  const picked = [poses.indexOf(pose) > 0 ? pose : poses[0], colours.indexOf(colour) > 0 ? colour : colours[0]];
  if (picked[0] && picked[0] !== poses[0]) root.dataset.logoPose = picked[0];
  if (picked[1] && picked[1] !== colours[0]) root.dataset.logoColour = picked[1];
  // the pick's icons: the browser tab's, the Home Screen's and the installed app's
  if (root.dataset.logoPose || root.dataset.logoColour) {
    for (const { rel, file } of links) {
      const el = document.querySelector(`link[rel="${rel}"]`);
      if (el) el.href = `${iconsAt}${picked.join('-')}/${file}`;
    }
  }
})();
