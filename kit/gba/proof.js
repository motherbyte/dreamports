// What the proof tools (tools/README.md) need from a game. With ?proof in the page's address, the game
// keeps no time of its own: it runs a frame only when a tool asks for one, with the buttons the tool gives, and
// hands over the frame it drew. With ?proof=record it plays as usual and keeps the buttons it read at each frame,
// which a tool can give it back with ?proof to run the same game again; a tool can also give it frames to play
// first, such as another recording's, before the player takes over. Without either, none of this runs.
//
// The game's page names its screen and the player's buttons with proof.watch(screen, input), and its clocks
// (clock.js), that player's input (input.js) and the kit's sound (sound/audio.js) do the rest. A tool reaches it on the page as `dreamportsProof`:
// - `mode`: 'play' with ?proof, 'record' with ?proof=record
// - `buttons`: the game's buttons, each { name, console }, `console` being the console's button it is (a name in KEY,
//   input.js, or in kit/consoles.js for another console's kit, whose layout says so in `console`), or null for one of
//   its own, such as an extra's. `gba` is the same, under the name it had first
// - `ready`: resolves once the game runs, which in play mode means it waits for its first frame
// - `step(frame)`: in play mode, runs one frame with the buttons in `frame.held` held and those in
//   `frame.pressed` just pressed (without `pressed`, those held now and not at the frame before), and resolves
//   to what the screen shows after it, as ImageData; a frame at a time. `frame.next`, if given, is what the
//   next frame holds, for a game that reads its buttons in the V-blank at the end of this one (input.js nextHeld)
// - `heard`: in play mode, what the last frame sounded like: an Int16Array of its samples, left and right, at the
//   console's mix rate (65536 a second) and in its 10-bit units around the bias, or null for a game with no sound
// - `sounds`: the same for every screen of a page with several players (watch(screen, input, slot)), in the order of
//   their slots, each null for a console whose sound the page doesn't make (listen(play, rate, seconds, slot))
// - `video`: in play mode, the video hardware (video.js) that drew the last frame, which prove compares with the original's
// - `drawList`: in play mode, on a console whose kit keeps one, the hash of what the last frame gave the console's graphics
//   chip, which a game proven by draw lists is compared by (kit/c/game.js, docs/STANDARD.md), and `drawListBytes()` the
//   whole list, as the tools write the original's (tools/lib/draw-lists.mjs), or null when it was too long to keep
// - `neverInPlay`: in play mode, why no player could ever see the last frame, as a game's code says with its own words when
//   a start point has left it somewhere it never is in real play, or null; prove fails on it (tools/README.md, Start points)
// - `pictures()`: in play mode, what every screen of the page shows, when it has several players (watch(screen, input, slot)),
//   each as ImageData, in the order of their slots; `step({ players: [frame, …] })` gives each player's own frame
// - `frames`: in record mode, what the game read at every frame so far, as { held, pressed }, ready for step()
// - `replay(frames)`: in record mode, before the game starts, frames for it to play first, each { held } with the
//   console's names for its buttons (or the game's own), as a recording has them; the player's buttons do nothing
//   until the last of them has run, and `frames` keeps them with the player's own
// - `replaying`: in record mode, how many of those frames are still to run

// the console's clock and a frame of it (sound/apu.js)
const CPU_HZ = 16777216, FRAME_CYCLES = 280896;

const asked = new URLSearchParams(location.search).get('proof');

/** The proof mode, or null: proof.mode is 'play' or 'record'. */
export const proof = asked === null ? null : createProof(asked === 'record' ? 'record' : 'play');

function createProof(mode) {
  let screen = null, wanted = null, running = null, drawn = null, started;
  const slots = [];   // each player's screen and input, when a page has several of them on one link (watch())
  // each console's sound by its slot, which fills two lists of samples at `rate` with what plays next, and what the last
  // frame played
  const sounds = [];
  let heard = [];
  // what the frames wait for, such as the sound engine starting (wait()), and what the frame running now waits for to
  // end, such as its disc's sectors (hold())
  let waiting = 0, holding = null;
  const frames = [];
  let replays = [];   // in record mode, the frames a tool gave to run before the player's own (replay())
  const ready = new Promise(resolve => { started = resolve; });
  const picture = () => screen?.getContext('2d')?.getImageData(0, 0, screen.width, screen.height) ?? null;
  // a frame's sound: the samples a frame's time holds at the sound's rate, 1097 or 1098 of them at the console's mix
  // rate, kept in its 10-bit units (the sound's 1 is 512 of them), or null for a game with no sound
  const hear = own => {
    if (!own) return null;
    const step = own.rate * own.seconds;
    const count = Math.floor((own.played + 1) * step) - Math.floor(own.played * step);
    own.played++;
    const left = new Float32Array(count), right = new Float32Array(count), samples = new Int16Array(count * 2);
    own.play(left, right);
    for (let i = 0; i < count; i++) { samples[i * 2] = Math.round(left[i] * 512); samples[i * 2 + 1] = Math.round(right[i] * 512); }
    return samples;
  };
  // a button by the game's name: the first of its buttons that is this one of the console's, or the name as it is
  const named = name => {
    const layout = state.input?.layout;
    return layout?.buttons.find(b => (layout.console ?? layout.gba)?.[b] === name) ?? name;
  };
  const state = {
    mode,
    /** the player's input whose buttons the proof holds or keeps (input.js) */
    input: null,
    /** Names the game's screen and the player whose buttons a tool plays or records; a page with several players
     *  names each one's with its `slot`, the first being the one a tool records. */
    watch(canvas, input, slot = 0) {
      slots[slot] = { canvas, input };
      if (slot === 0) {
        screen = canvas;
        state.input = input;
      }
    },
    /** Which slot a player's input is, or -1 when no tool plays it. */
    slotOf(input) { return slots.findIndex(s => s?.input === input); },
    /** The frame running now for the player with `input`: in play mode what a tool gave it (without `players`, the first
     *  player gets the frame and the others hold nothing), and in record mode the first player's next frame to replay. */
    frameOf(input) {
      const slot = state.slotOf(input);
      if (mode === 'play') return slot < 0 || !running ? null : running.players ? running.players[slot] ?? { held: [] } : slot === 0 ? running : { held: [] };
      return slot === 0 ? state.frame : null;
    },
    /** In play mode, what the next frame holds for the player with `input`, when the tool says. */
    nextOf(input) {
      const slot = state.slotOf(input);
      if (mode !== 'play' || slot < 0) return null;
      return (running?.players ? running.players[slot]?.next : slot === 0 ? running?.next : null) ?? null;
    },
    /** In play mode, the frames a clock runs now: the one a tool asked for, or none (clock.js). */
    take() {
      started();
      if (!wanted || waiting) return 0;
      running = wanted;
      wanted = null;
      const done = drawn;
      drawn = null;
      // once the loop that runs it has drawn it: a microtask runs when that loop's callback has returned, or once the
      // frame has ended, when it was held up (hold()). The sound the frame queued then plays for a frame's time
      holding = null;
      queueMicrotask(() => {
        const end = () => { heard = Array.from(sounds, hear); done(picture()); };
        if (holding) holding.then(end, end);
        else end();
      });
      return 1;
    },
    /** In play mode, names what plays the game's sound: `play(left, right)` fills both with its next samples, at
     *  `sampleRate` (sound/audio.js), a frame lasting `seconds` on a console that isn't the Game Boy Advance. A page with
     *  several players names each one's with its `slot` (watch()). */
    listen(play, rate, seconds = FRAME_CYCLES / CPU_HZ, slot = 0) { sounds[slot] = { play, rate, seconds, played: 0 }; },
    /** In play mode, says the frame running now ends, and is drawn, once `promise` settles: a game that paused
     *  partway through it, as one waiting for its disc's sectors does (kit/c/game.js). */
    hold(promise) { holding = promise; },
    /** In play mode, holds the game's frames until `promise` settles, such as the sound engine starting. */
    wait(promise) {
      waiting++;
      const go = () => { waiting--; };
      promise.then(go, go);
    },
    /** The frame running now, as a tool gave it: in play mode the one it asked for, and in record mode the next of
     *  those it gave to replay, or null once they're over (input.js). */
    get frame() {
      if (mode === 'play') return running;
      const next = replays[frames.length];
      return next ? { held: next.held.map(named) } : null;
    },
    /** In play mode, what the next frame holds when the tool says (`step`'s `next`), or null. */
    get next() { return mode === 'play' ? running?.next ?? null : null; },
    /** In record mode, keeps what the game read at a frame (input.js). */
    record(frame) { if (mode === 'record') { frames.push(frame); started(); } },
  };
  globalThis.dreamportsProof = {
    mode,
    get buttons() {
      const layout = state.input?.layout;
      return layout ? layout.buttons.map(name => ({ name, gba: layout.gba?.[name] ?? null, console: layout.console?.[name] ?? layout.gba?.[name] ?? null })) : [];
    },
    ready,
    step(frame = {}) {
      if (mode !== 'play') return Promise.reject(new Error('step() runs a frame with ?proof in the address, not ?proof=record.'));
      if (wanted || drawn) return Promise.reject(new Error('A frame is already running: wait for it before the next.'));
      const own = f => ({ held: [...(f.held ?? [])], ...(f.pressed ? { pressed: [...f.pressed] } : {}), ...(f.next ? { next: [...f.next] } : {}) });
      wanted = { ...own(frame), ...(frame.players ? { players: frame.players.map(own) } : {}) };
      return new Promise(resolve => { drawn = resolve; });
    },
    frames,
    pictures() { return slots.map(({ canvas }) => canvas.getContext('2d').getImageData(0, 0, canvas.width, canvas.height)); },
    replay(list) {
      if (mode !== 'record') throw new Error('replay() gives frames to run first with ?proof=record in the address.');
      if (frames.length) throw new Error('The game has started: replay() gives its frames before it does.');
      replays = list.map(frame => ({ held: [...(frame.held ?? [])] }));
    },
    get replaying() { return Math.max(0, replays.length - frames.length); },
    get heard() { return heard[0] ?? null; },
    get sounds() { return slots.map((_, slot) => heard[slot] ?? null); },
    video: null,
    neverInPlay: null,
  };
  return state;
}
