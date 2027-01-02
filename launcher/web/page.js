// The browser's page as the launcher's window (sdl.c): what it draws, in WebGL, and what the player presses, touches,
// hears and picks. It decides nothing of its own: where a press lands and how a screen looks is the launcher's.
//
// SPDX-License-Identifier: MIT

const words = new TextDecoder(), utf8 = new TextEncoder();
const QUIET = 250;
/** How much sound waits to be played, in seconds: keeps latency tight while covering a frame. */
const AHEAD = 0.025;

// SDL's events (SDL3/SDL.h)
const THEME = 0x108, BACKGROUND = 0x103, FOREGROUND = 0x106, EXPOSED = 0x204, RESIZED = 0x206, PIXELS = 0x207, FOCUS = 0x20E, BLUR = 0x20F, SCALE = 0x214,
  FULL = 0x217, LEFT_FULL = 0x218, KEY_DOWN = 0x300, KEY_UP = 0x301, TEXT = 0x303, MOVE = 0x400, DOWN = 0x401, UP = 0x402, WHEEL = 0x403, AXIS = 0x650,
  PAD_DOWN = 0x651, PAD_ADDED = 0x653, PAD_REMOVED = 0x654, TOUCH = 0x700, TOUCH_UP = 0x701, TOUCH_MOVE = 0x702, TOUCH_OFF = 0x703,
  DROP = 0x1000, DROP_BEGIN = 0x1002, DROP_END = 0x1003, TARGETS_RESET = 0x2000, PICKED = 1, PICKED_END = 2;

// a key's place on the keyboard, as SDL numbers it (USB's own numbers)
const PLACES = {
  Enter: 40, Escape: 41, Backspace: 42, Tab: 43, Space: 44, Minus: 45, Equal: 46, BracketLeft: 47, BracketRight: 48, Backslash: 49, IntlHash: 50,
  Semicolon: 51, Quote: 52, Backquote: 53, Comma: 54, Period: 55, Slash: 56, CapsLock: 57, PrintScreen: 70, ScrollLock: 71, Pause: 72, Insert: 73,
  Home: 74, PageUp: 75, Delete: 76, End: 77, PageDown: 78, ArrowRight: 79, ArrowLeft: 80, ArrowDown: 81, ArrowUp: 82, NumLock: 83, NumpadDivide: 84,
  NumpadMultiply: 85, NumpadSubtract: 86, NumpadAdd: 87, NumpadEnter: 88, NumpadDecimal: 99, IntlBackslash: 100, ContextMenu: 101, NumpadEqual: 103,
  ControlLeft: 224, ShiftLeft: 225, AltLeft: 226, MetaLeft: 227, ControlRight: 228, ShiftRight: 229, AltRight: 230, MetaRight: 231,
};
for (let i = 0; i < 26; i++) PLACES[`Key${String.fromCharCode(65 + i)}`] = 4 + i;
for (let i = 1; i <= 10; i++) { PLACES[`Digit${i % 10}`] = 29 + i; PLACES[`Numpad${i % 10}`] = 88 + i; }
for (let i = 1; i <= 12; i++) PLACES[`F${i}`] = 57 + i;
const NAMED = { Enter: 13, Escape: 27, Backspace: 8, Tab: 9, Space: 32, Delete: 127 };
// SDL's controller buttons by the browser's standard ones, and the two triggers, which are axes to SDL
const BUTTONS = [0, 1, 2, 3, 9, 10, -1, -1, 4, 6, 7, 8, 11, 12, 13, 14, 5];

const VERTEX = `#version 300 es
in vec2 at; in vec4 tint; in vec2 uv; uniform vec4 fit; out vec4 colour; out vec2 place;
void main() { gl_Position = vec4(at * fit.xy + fit.zw, 0.0, 1.0); colour = tint; place = uv; }`;
// sharp pixels at any size, as SDL's own renderers draw them
const FRAGMENT = `#version 300 es
precision highp float; in vec4 colour; in vec2 place; uniform sampler2D picture; uniform int kind; uniform vec2 size; out vec4 drawn;
void main() {
  vec2 uv = place;
  if (kind == 2) {
    vec2 box = clamp(fwidth(uv) * size, 1e-5, 1.0);
    vec2 tx = uv * size - 0.5 * box;
    vec2 offset = smoothstep(1.0 - box, vec2(1.0), fract(tx));
    uv = (floor(tx) + 0.5 + offset) / size;
  }
  drawn = kind == 3 ? colour : colour * texture(picture, uv);
}`;

/** `canvas` fills the page. `memory()`, `wait` and `files` are as launcher.js has them. */
export function createPage({ canvas, memory, wait, files, place = () => {}, shown = () => {}, named = title => { document.title = title; }, sound = new URL('./sound.js', import.meta.url), ask = fetch.bind(globalThis), open = url => globalThis.open(url, '_blank', 'noopener') }) {
  const text = at => {
    const all = new Uint8Array(memory());
    return words.decode(all.slice(at, all.indexOf(0, at)));
  };
  const floats = (at, count) => new Float32Array(memory(), at, count);
  const ints = (at, count) => new Int32Array(memory(), at, count);
  const say = (at, room, said) => {
    let made = utf8.encode(said);
    if (made.length >= room) made = utf8.encode(words.decode(made.subarray(0, room - 1)).replace(/\uFFFD+$/, ''));
    const to = new Uint8Array(memory(), at, room);
    to.set(made.subarray(0, room - 1));
    to[Math.min(made.length, room - 1)] = 0;
  };

  /* ---- What happened, until the launcher asks ---- */
  const happened = [];
  let wakeFrame = 0, hiddenFallback = null;
  const flushWake = () => {
    wakeFrame = 0;
    const all = [...wake];
    all.forEach(go => go());
  };
  const tell = (type, i = [], f = [], said = '') => {
    happened.push({ type, i, f, said });
    if (type === BACKGROUND && hiddenFallback) hiddenFallback();
    if (!wake.size) return;
    if (document.hidden) flushWake();
    else if (!wakeFrame) wakeFrame = requestAnimationFrame(flushWake);
  };
  const wake = new Set();

  /* ---- The window ---- */
  const dark = matchMedia('(prefers-color-scheme: dark)');
  const safe = document.createElement('div');
  safe.style.cssText = 'position:fixed;visibility:hidden;pointer-events:none;padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left)';
  document.body.append(safe);
  const shape = { w: 1, h: 1, pw: 1, ph: 1, scale: 1, hz: 60, safe: [0, 0, 1, 1] };
  function measure() {
    const box = canvas.getBoundingClientRect();
    const scale = globalThis.devicePixelRatio || 1;
    const w = Math.max(1, Math.round(box.width)), h = Math.max(1, Math.round(box.height));
    const pw = Math.max(1, Math.round(box.width * scale)), ph = Math.max(1, Math.round(box.height * scale));
    const pad = getComputedStyle(safe), edge = side => parseFloat(pad[`padding${side}`]) || 0;
    const area = [edge('Left'), edge('Top'), w - edge('Left') - edge('Right'), h - edge('Top') - edge('Bottom')];
    const same = w === shape.w && h === shape.h && pw === shape.pw && ph === shape.ph && String(area) === String(shape.safe);
    const scaled = scale !== shape.scale;
    Object.assign(shape, { w, h, pw, ph, scale, safe: area });
    if (canvas.width !== pw) canvas.width = pw;
    if (canvas.height !== ph) canvas.height = ph;
    if (scaled) tell(SCALE);
    if (!same) { tell(RESIZED, [w, h]); tell(PIXELS, [pw, ph]); }
  }
  new ResizeObserver(measure).observe(canvas);
  addEventListener('resize', measure);
  dark.addEventListener('change', () => tell(THEME));
  document.addEventListener('visibilitychange', () => tell(document.hidden ? BACKGROUND : FOREGROUND));
  addEventListener('focus', () => tell(FOCUS));
  addEventListener('blur', () => tell(BLUR));
  const full = () => Boolean(document.fullscreenElement ?? document.webkitFullscreenElement);
  for (const name of ['fullscreenchange', 'webkitfullscreenchange']) document.addEventListener(name, () => { tell(full() ? FULL : LEFT_FULL); measure(); });

  /* ---- Drawing ---- */
  const gl = canvas.getContext('webgl2', { alpha: false, antialias: false, depth: false, stencil: false, preserveDrawingBuffer: false, powerPreference: 'high-performance' });
  if (!gl) throw new Error('This browser can\'t draw the launcher: it has no WebGL 2.');
  let program, fit, kind, sized, box, order, boxCap, orderCap, pictures, nextPicture, into, mixed, bound;
  function ready() {
    const part = (type, source) => {
      const made = gl.createShader(type);
      gl.shaderSource(made, source);
      gl.compileShader(made);
      return made;
    };
    program = gl.createProgram();
    gl.attachShader(program, part(gl.VERTEX_SHADER, VERTEX));
    gl.attachShader(program, part(gl.FRAGMENT_SHADER, FRAGMENT));
    ['at', 'tint', 'uv'].forEach((name, i) => gl.bindAttribLocation(program, i, name));
    gl.linkProgram(program);
    gl.useProgram(program);
    [fit, kind, sized] = ['fit', 'kind', 'size'].map(name => gl.getUniformLocation(program, name));
    box = gl.createBuffer();
    order = gl.createBuffer();
    boxCap = 0;
    orderCap = 0;
    gl.bindVertexArray(gl.createVertexArray());
    gl.bindBuffer(gl.ARRAY_BUFFER, box);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, order);
    [[2, 0], [4, 8], [2, 24]].forEach(([count, from], i) => { gl.enableVertexAttribArray(i); gl.vertexAttribPointer(i, count, gl.FLOAT, false, 32, from); });
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    gl.pixelStorei(gl.PACK_ALIGNMENT, 1);
    pictures = new Map();
    nextPicture = 1;
    into = 0;
    mixed = -1;
    bound = null;
  }
  ready();
  canvas.addEventListener('webglcontextlost', event => event.preventDefault());
  canvas.addEventListener('webglcontextrestored', () => {
    const old = [...pictures];
    const next = nextPicture;
    ready();
    nextPicture = next;
    for (const [id, { w, h }] of old) newPicture(w, h, id);
    tell(TARGETS_RESET);
    tell(EXPOSED);
  });
  function newPicture(w, h, id = nextPicture++) {
    const made = { texture: gl.createTexture(), w, h, frame: null, scale: 1 };
    gl.bindTexture(gl.TEXTURE_2D, made.texture);
    bound = made;
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, side, gl.CLAMP_TO_EDGE);
    for (const way of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, way, gl.LINEAR);
    pictures.set(id, made);
    return id;
  }
  const bind = made => { if (bound !== made) { gl.bindTexture(gl.TEXTURE_2D, made.texture); bound = made; } };
  function aim(id) {
    const made = pictures.get(id);
    if (id && made && !made.frame) {
      made.frame = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, made.frame);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, made.texture, 0);
    } else gl.bindFramebuffer(gl.FRAMEBUFFER, made?.frame ?? null);
    into = made ? id : 0;
  }
  // the window's first row is the picture's last to WebGL; a picture of the launcher's own is the way up it was put
  function room() {
    const made = pictures.get(into);
    const w = made?.w ?? shape.pw, h = made?.h ?? shape.ph;
    gl.viewport(0, 0, w, h);
    gl.uniform4f(fit, 2 / w, (made ? 2 : -2) / h, -1, made ? -1 : 1);
  }
  function mix(blend) {
    if (blend === mixed) return;
    mixed = blend;
    if (!blend) { gl.disable(gl.BLEND); return; }
    gl.enable(gl.BLEND);
    if (blend === 2) gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE, gl.ZERO, gl.ONE);
    else gl.blendFuncSeparate(blend === 16 ? gl.ONE : gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  function paint(id, vertices, indices, blend, scale) {
    const made = pictures.get(id);
    if (made) {
      bind(made);
      if ((made.scale !== 0) !== (scale !== 0)) {
        const way = scale ? gl.LINEAR : gl.NEAREST;
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, way);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, way);
      }
      made.scale = scale;
      gl.uniform2f(sized, made.w, made.h);
    }
    gl.uniform1i(kind, made ? scale : 3);
    room();
    mix(blend);
    if (vertices.byteLength > boxCap) {
      boxCap = Math.max(vertices.byteLength, 4096);
      gl.bufferData(gl.ARRAY_BUFFER, boxCap, gl.DYNAMIC_DRAW);
    }
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, vertices);
    if (indices) {
      if (indices.byteLength > orderCap) {
        orderCap = Math.max(indices.byteLength, 1024);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, orderCap, gl.DYNAMIC_DRAW);
      }
      gl.bufferSubData(gl.ELEMENT_ARRAY_BUFFER, 0, indices);
      gl.drawElements(gl.TRIANGLES, indices.length, gl.UNSIGNED_INT, 0);
    } else gl.drawArrays(gl.TRIANGLES, 0, vertices.length / 8);
  }
  const quad = new Float32Array(48);

  /* ---- Keys, the mouse, touches and dropped files ---- */
  const typed = document.createElement('input');
  typed.type = 'text';
  typed.autocapitalize = 'off';
  typed.autocomplete = 'off';
  typed.spellcheck = false;
  typed.setAttribute('aria-hidden', 'true');
  typed.tabIndex = -1;
  typed.style.cssText = 'position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0;border:0;padding:0;font-size:16px;pointer-events:none';
  document.body.append(typed);
  let typing = false;
  const other = event => event.target instanceof Element && event.target !== typed && event.target !== canvas && event.target.closest('input,textarea,select,button,a,[contenteditable]');
  const mods = event => (event.shiftKey ? 1 : 0) | (event.ctrlKey ? 0x40 : 0) | (event.altKey ? 0x100 : 0) | (event.metaKey ? 0x400 : 0);
  function key(event) {
    if (other(event)) return;
    const down = event.type === 'keydown', place = PLACES[event.code] ?? 0;
    const letter = event.key.length === 1 ? event.key.toLowerCase().codePointAt(0) : 0;
    const code = NAMED[event.code] ?? (letter || ((place | 0x40000000) >>> 0));
    if (place || letter) tell(down ? KEY_DOWN : KEY_UP, [place, code, mods(event), event.repeat ? 1 : 0]);
    // the browser's own shortcuts stay the browser's
    if (event.ctrlKey || event.metaKey || (event.altKey && !/^Alt/.test(event.code))) return;
    if (down && typing && event.target !== typed && event.key.length === 1) tell(TEXT, [], [], event.key);
    if (event.target === typed && (event.key.length === 1 || event.key === 'Unidentified' || event.key === 'Process')) return;
    if (event.code !== 'F5' && event.code !== 'F12') event.preventDefault();
  }
  addEventListener('keydown', key);
  addEventListener('keyup', key);
  // a phone's own keyboard types into the hidden box, which always holds one character so that deleting can be told
  const empty = () => { typed.value = ' '; typed.setSelectionRange(1, 1); };
  typed.addEventListener('input', event => {
    if (event.isComposing) return;
    const now = typed.value;
    if (!now.length) { tell(KEY_DOWN, [42, 8, 0, 0]); tell(KEY_UP, [42, 8, 0, 0]); } else if (now.slice(1)) tell(TEXT, [], [], now.slice(1));
    empty();
  });
  typed.addEventListener('compositionend', () => { if (typed.value.slice(1)) tell(TEXT, [], [], typed.value.slice(1)); empty(); });

  const where = event => {
    const at = canvas.getBoundingClientRect();
    return [event.clientX - at.left, event.clientY - at.top];
  };
  let last = [0, 0], first = null;
  // `finger` says the mouse is a finger, which the launcher shows other help for than for a real one
  function mouse(type, button, x, y, finger = 0) {
    if (type === MOVE) tell(MOVE, [0, finger], [x, y, x - last[0], y - last[1]]);
    else tell(type, [button, finger], [x, y]);
    last = [x, y];
  }
  const pressed = event => [1, 2, 3, 4, 5][event.button] ?? 1;
  canvas.addEventListener('pointerdown', event => {
    event.preventDefault();
    const [x, y] = where(event);
    try { canvas.setPointerCapture(event.pointerId); } catch { /* let go already */ }
    if (event.pointerType !== 'touch') { mouse(DOWN, pressed(event), x, y); return; }
    // as SDL does, the first finger is the mouse too, told first
    if (first === null) { first = event.pointerId; mouse(MOVE, 0, x, y, 1); mouse(DOWN, 1, x, y, 1); }
    tell(TOUCH, [event.pointerId + 1], [x / shape.w, y / shape.h]);
  });
  canvas.addEventListener('pointermove', event => {
    const all = event.pointerType === 'touch' ? event.getCoalescedEvents?.() ?? [] : [];
    for (const each of all.length ? all : [event]) {
      const [x, y] = where(each);
      if (event.pointerType !== 'touch') { mouse(MOVE, 0, x, y); continue; }
      if (event.pointerId === first) mouse(MOVE, 0, x, y, 1);
      tell(TOUCH_MOVE, [event.pointerId + 1], [x / shape.w, y / shape.h]);
    }
  });
  for (const name of ['pointerup', 'pointercancel']) {
    canvas.addEventListener(name, event => {
      const [x, y] = where(event);
      if (event.pointerType !== 'touch') { mouse(UP, pressed(event), x, y); return; }
      if (event.pointerId === first) { first = null; mouse(UP, 1, x, y, 1); }
      tell(name === 'pointerup' ? TOUCH_UP : TOUCH_OFF, [event.pointerId + 1], [x / shape.w, y / shape.h]);
    });
  }
  canvas.addEventListener('contextmenu', event => event.preventDefault());
  canvas.addEventListener('wheel', event => {
    if (event.ctrlKey) return;
    event.preventDefault();
    const step = event.deltaMode === 1 ? 3 : event.deltaMode === 2 ? 1 : 100;
    tell(WHEEL, [], [event.deltaX / step, -event.deltaY / step]);
  }, { passive: false });
  let picks = 0;
  const hold = async file => {
    const path = `/picked/${Date.now().toString(36)}-${++picks}/${file.webkitRelativePath || file.name}`;
    // a cartridge is small enough to have at hand; a disc is read where it lies
    if (file.size <= 64 << 20) files().put(path, new Uint8Array(await file.arrayBuffer()));
    else files().blob(path, file);
    return path;
  };
  addEventListener('dragover', event => event.preventDefault());
  addEventListener('drop', async event => {
    event.preventDefault();
    const all = [...event.dataTransfer?.files ?? []];
    if (!all.length) return;
    tell(DROP_BEGIN);
    for (const file of all) tell(DROP, [], [], await hold(file));
    tell(DROP_END);
  });

  /* ---- Controllers ---- */
  const pads = new Map();
  let padsMade = 0;
  const axis = value => Math.max(-32768, Math.min(32767, Math.round(value * 32767)));
  const kindOf = name => (/dualsense|0ce6|0df2/i.test(name) ? 6 : /dualshock 4|09cc|05c4|ps4/i.test(name) ? 5 : /054c.*0268|ps3/i.test(name) ? 4
    : /057e|switch|pro controller/i.test(name) ? 7 : /xbox|045e|xinput/i.test(name) ? 3 : 1);
  function look() {
    const here = [...(navigator.getGamepads?.() ?? [])].filter(pad => pad?.connected && (pad.mapping === 'standard' || pad.buttons.length >= 10));
    for (const pad of here) {
      let held = [...pads.values()].find(each => each.index === pad.index);
      if (!held) {
        held = { id: ++padsMade, index: pad.index, buttons: 0, axes: [0, 0, 0, 0, 0, 0], name: pad.id.replace(/\s*\((?:STANDARD GAMEPAD|Vendor).*$/i, '').trim() || 'Controller', type: kindOf(pad.id) };
        pads.set(held.id, held);
        tell(PAD_ADDED, [held.id]);
      }
      let buttons = 0;
      pad.buttons.forEach((button, i) => { if (button.pressed && BUTTONS[i] >= 0) buttons |= 1 << BUTTONS[i]; });
      const axes = [...[0, 1, 2, 3].map(i => axis(pad.axes[i] ?? 0)), axis(pad.buttons[6]?.value ?? 0), axis(pad.buttons[7]?.value ?? 0)];
      for (let i = 0; i < 15; i++) if (buttons >> i & 1 && !(held.buttons >> i & 1)) tell(PAD_DOWN, [held.id, i]);
      axes.forEach((value, i) => { if (value !== held.axes[i]) tell(AXIS, [held.id, i, value]); });
      Object.assign(held, { buttons, axes, pad });
    }
    for (const [id, held] of pads) if (!here.some(pad => pad.index === held.index)) { pads.delete(id); tell(PAD_REMOVED, [id]); }
  }

  /* ---- Sound: pieces sent to the page's sound thread ---- */
  let heard = null, out = null, held = true, sent = 0, began = 0;
  function start() {
    if (heard) return;
    const Kind = globalThis.AudioContext ?? globalThis.webkitAudioContext;
    if (!Kind) return;
    heard = new Kind({ latencyHint: 'interactive' });
    heard.audioWorklet?.addModule(sound).then(() => {
      out = new AudioWorkletNode(heard, 'dreamports-launcher', { numberOfInputs: 0, outputChannelCount: [2] });
      out.connect(heard.destination);
      // what it has played is told by it, so a page held up doesn't think it has more waiting than it does
      out.port.onmessage = event => { began = event.data; };
    }).catch(() => {});
  }
  // a browser lets a page be heard once the player has pressed something
  for (const name of ['pointerdown', 'pointerup', 'keydown']) addEventListener(name, () => { if (heard?.state === 'suspended' && !held) void heard.resume(); }, true);

  /* ---- Files the player picks ---- */
  function pick(what, name, pattern, many) {
    if (what === 2) { files().folder('/saved'); tell(PICKED, [], [], `/saved/${name.split('/').pop() || 'dreamports'}`); tell(PICKED_END); return; }
    const choose = document.createElement('input');
    choose.type = 'file';
    choose.multiple = Boolean(many);
    if (what === 1) choose.webkitdirectory = true;
    // an iPhone greys out every kind it doesn't know, so it's only told of pictures and the like
    else if (pattern && pattern !== '*' && !/iP(hone|ad|od)|Macintosh.*Mobile/.test(navigator.userAgent)) choose.accept = pattern.split(';').map(each => `.${each.replace(/^\*?\./, '')}`).join(',');
    choose.style.display = 'none';
    document.body.append(choose);
    const done = async () => {
      choose.remove();
      for (const file of choose.files ?? []) tell(PICKED, [], [], await hold(file));
      tell(PICKED_END);
    };
    choose.addEventListener('change', done, { once: true });
    choose.addEventListener('cancel', done, { once: true });
    choose.click();
  }

  let unseen = true, answer = new Uint8Array(0), lastRafAt = 0, nextFrameAt = 0;
  const hzDeltas = [];
  measure();
  happened.length = 0;
  const COMMON_HZ = [60, 75, 90, 120, 144, 165, 240];
  const noteRafDelta = now => {
    if (lastRafAt > 0) {
      const took = now - lastRafAt;
      if (took > 2 && took < 50) {
        hzDeltas.push(took);
        if (hzDeltas.length > 24) hzDeltas.shift();
        if (hzDeltas.length >= 6) {
          const sorted = [...hzDeltas].sort((a, b) => a - b);
          const rawHz = 1000 / sorted[sorted.length >> 1];
          let snapped = rawHz;
          for (const c of COMMON_HZ) {
            if (Math.abs(rawHz - c) / c <= 0.02) { snapped = c; break; }
          }
          shape.hz = snapped;
        }
      }
    }
    lastRafAt = now;
  };
  const page = {
    wait(ms) {
      wait(() => new Promise(go => {
        let timer = 0, frame = 0, done = false;
        const on = () => {
          if (done) return;
          done = true;
          clearTimeout(timer);
          cancelAnimationFrame(frame);
          wake.delete(on);
          if (hiddenFallback === armHidden) hiddenFallback = null;
          go();
        };
        const armHidden = () => {
          if (!timer && !done) timer = setTimeout(() => { lastRafAt = 0; nextFrameAt = 0; on(); }, QUIET);
        };
        if (ms < 0) {
          const targetHz = -ms >= 30 ? -ms : 60;
          const targetPeriod = 1000 / targetHz;
          if (document.hidden) {
            armHidden();
            return;
          }
          hiddenFallback = armHidden;
          const stepRaf = () => {
            frame = requestAnimationFrame(now => {
              if (done) return;
              noteRafDelta(now);
              const dispPeriod = 1000 / Math.max(30, shape.hz);
              if (nextFrameAt <= 0 || now - nextFrameAt > targetPeriod || nextFrameAt - now > targetPeriod * 2) {
                nextFrameAt = now;
              }
              if (shape.hz > targetHz * 1.05 && now + 0.45 * dispPeriod < nextFrameAt) {
                stepRaf();
                return;
              }
              nextFrameAt += targetPeriod;
              if (nextFrameAt < now) nextFrameAt = now + targetPeriod;
              on();
            });
          };
          stepRaf();
        } else {
          lastRafAt = 0;
          timer = setTimeout(on, ms);
          wake.add(on);
        }
      }));
    },
    now: () => performance.now(),
    place: at => place(text(at)),
    window_get: what => [shape.w, shape.h, shape.pw, shape.ph, shape.scale, ...shape.safe, full() ? 1 : 0, dark.matches ? 2 : 1, Math.round(shape.hz)][what] ?? 0,
    window_title(at) { named(text(at)); },
    window_fullscreen(on) {
      const root = document.documentElement;
      const go = on ? root.requestFullscreen ?? root.webkitRequestFullscreen : document.exitFullscreen ?? document.webkitExitFullscreen;
      if (!go) return 0;
      Promise.resolve(go.call(on ? root : document)).catch(() => tell(full() ? FULL : LEFT_FULL));
      return 1;
    },
    window_cursor(shown) { canvas.style.cursor = shown ? '' : 'none'; },
    window_text(on) {
      typing = Boolean(on);
      if (typing && matchMedia('(pointer: coarse)').matches) { empty(); typed.focus({ preventScroll: true }); } else typed.blur();
    },
    window_open(at) { open(text(at)); return 1; },
    window_copy(at) { if (!navigator.clipboard) return 0; navigator.clipboard.writeText(text(at)).catch(() => {}); return 1; },
    event(i, f, said, cap) {
      if (!happened.length) look();
      const next = happened.shift();
      if (!next) return 0;
      ints(i, 4).set(next.i.slice(0, 4));
      floats(f, 4).set(next.f.slice(0, 4));
      say(said, cap, next.said);
      return next.type;
    },
    pad_count(at, cap) {
      look();
      const ids = [...pads.keys()].slice(0, cap);
      ints(at, ids.length).set(ids);
      return ids.length;
    },
    pad_read(id, buttons, axes, type, name, cap) {
      const pad = pads.get(id);
      if (!pad) return 0;
      ints(buttons, 1)[0] = pad.buttons;
      ints(axes, 6).set(pad.axes);
      ints(type, 1)[0] = pad.type;
      say(name, cap, pad.name);
      return 1;
    },
    pad_rumble(id, low, high, ms) {
      const shake = pads.get(id)?.pad?.vibrationActuator;
      if (!shake?.playEffect) return 0;
      shake.playEffect('dual-rumble', { duration: ms, strongMagnitude: low / 65535, weakMagnitude: high / 65535 }).catch(() => {});
      return 1;
    },
    vibrate: ms => (navigator.vibrate?.(ms) ? 1 : 0),
    can_vibrate: () => (navigator.vibrate && matchMedia('(pointer: coarse)').matches ? 1 : 0),
    audio_open() { start(); return heard?.sampleRate ?? 0; },
    audio_wants() {
      if (!out || held || heard.state !== 'running') return 0;
      return Math.max(0, Math.ceil(heard.sampleRate * AHEAD) - (sent - began));
    },
    audio_put(at, count) {
      if (!out || !count) return;
      const piece = floats(at, count * 2).slice();
      sent += count;
      out.port.postMessage(piece, [piece.buffer]);
    },
    audio_hold(on) { held = Boolean(on); if (heard && !held && heard.state === 'suspended') heard.resume().catch(() => {}); },
    files_ask: (what, name, pattern, many) => pick(what, text(name), text(pattern), many),
    tex_new: (w, h) => newPicture(w, h),
    tex_free(id) {
      const made = pictures.get(id);
      if (!made) return;
      if (into === id) aim(0);
      if (bound === made) bound = null;
      if (made.frame) gl.deleteFramebuffer(made.frame);
      gl.deleteTexture(made.texture);
      pictures.delete(id);
    },
    tex_put(id, x, y, w, h, at, pitch) {
      const made = pictures.get(id);
      if (!made || w <= 0 || h <= 0) return;
      bind(made);
      gl.pixelStorei(gl.UNPACK_ROW_LENGTH, pitch >> 2);
      gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, w, h, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(memory(), at, pitch * (h - 1) + w * 4));
      gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
    },
    target: aim,
    clear(r, g, b, a) { gl.clearColor(r, g, b, a); gl.clear(gl.COLOR_BUFFER_BIT); },
    copy(id, at, flip, blend, scale, rgba) {
      const made = pictures.get(id);
      if (!made) return;
      const [sx, sy, sw, sh, dx, dy, dw, dh] = floats(at, 8);
      let u0 = sx / made.w, v0 = sy / made.h, u1 = (sx + sw) / made.w, v1 = (sy + sh) / made.h;
      if (flip & 1) [u0, u1] = [u1, u0];
      if (flip & 2) [v0, v1] = [v1, v0];
      const tint = [0, 8, 16, 24].map(bits => (rgba >>> bits & 255) / 255);
      [[dx, dy, u0, v0], [dx + dw, dy, u1, v0], [dx, dy + dh, u0, v1], [dx, dy + dh, u0, v1], [dx + dw, dy, u1, v0], [dx + dw, dy + dh, u1, v1]]
        .forEach(([x, y, u, v], i) => quad.set([x, y, ...tint, u, v], i * 8));
      paint(id, quad, null, blend, scale);
    },
    geometry: (id, vertices, count, indices, many, blend, scale) => paint(id, floats(vertices, count * 8), indices && many ? new Uint32Array(memory(), indices, many) : null, blend, scale),
    read(id, x, y, w, h, at) {
      const was = into, made = pictures.get(id);
      if (w <= 0 || h <= 0) return;
      aim(id);
      const to = new Uint8Array(memory(), at, w * h * 4);
      if (made) gl.readPixels(x, y, w, h, gl.RGBA, gl.UNSIGNED_BYTE, to);
      else {
        const all = new Uint8Array(w * h * 4);
        gl.readPixels(x, shape.ph - y - h, w, h, gl.RGBA, gl.UNSIGNED_BYTE, all);
        for (let row = 0; row < h; row++) to.set(all.subarray((h - 1 - row) * w * 4, (h - row) * w * 4), row * w * 4);
      }
      aim(was);
    },
    present() { gl.flush(); if (unseen) { unseen = false; shown(); } },
    fetch(method, url, token, accept, body, count, ms, most, size) {
      const got = wait(() => {
        const headers = { Accept: text(accept) };
        if (text(token)) headers.Authorization = `Bearer ${text(token)}`;
        if (body && count) headers['Content-Type'] = 'application/json';
        return ask(text(url), { method: text(method), headers, body: body && count ? new Uint8Array(memory(), body, count).slice() : undefined, signal: AbortSignal.timeout(ms), cache: 'no-store' })
          .then(async said => ({ status: said.status, bytes: new Uint8Array(await said.arrayBuffer()) })).catch(() => ({ status: 0, bytes: null }));
      });
      if (got === undefined) return 0;
      const large = most > 0 && got?.bytes?.length > most;
      ints(size, 1)[0] = large ? -1 : got?.bytes?.length ?? 0;
      if (!got?.status || large) return 0;
      answer = got.bytes;
      return got.status;
    },
    fetched(to, size) { new Uint8Array(memory(), to, size).set(answer.subarray(0, size)); answer = new Uint8Array(0); },
  };
  return { page, tell };
}
