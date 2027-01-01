// On the site, a game plays in the launcher: a game's own page (/play/<game>/), which its tools and its links from before
// #3090 open, sends the player on to the game's page there. With anything after the address, such as ?proof, which the
// tools use, or ?vs, two consoles on one screen, it stays. So it does in a browser that can't run the launcher.
(() => {
  const game = /^\/play\/([a-z0-9-]+)\//.exec(location.pathname)?.[1];
  let plain = null;
  try {
    plain = sessionStorage.getItem('dreamports:plain');
  } catch {}
  if (game && !location.search && !plain && window === window.top && typeof WebGL2RenderingContext === 'function') {
    location.replace(`/dreamports/${game}-dreamport/`);
  }
})();
