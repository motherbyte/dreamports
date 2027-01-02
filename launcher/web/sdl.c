/*
 * The part of SDL3 the launcher's window uses, in a browser (SDL3/SDL.h). What the window is, what was pressed and what
 * is drawn belong to the page, which page.js asks and tells through the calls below; this keeps what SDL itself would.
 *
 * The launcher waits in the middle of a function, as it does on a computer: web_wait() leaves it there and the page
 * comes back to it once the browser has shown a frame or the time is up (Binaryen's Asyncify, build.mjs).
 *
 * SPDX-License-Identifier: MIT
 */

#include <SDL3/SDL.h>

#include <stdio.h>

#define PAGE(name) __attribute__((import_module("page"), import_name(#name)))

/* ---- What the page does ---- */
/** Waits for the browser's next frame when `ms` is negative, or about `ms`. The only call here that leaves the launcher. */
PAGE(wait) extern void web_wait(double ms);
PAGE(now) extern double web_now(void);
/** The window: 0 width, 1 height, 2 pixels wide, 3 pixels high, 4 scale, 5 to 8 safe area, 9 full screen, 10 theme, 11 Hz. */
PAGE(window_get) extern double web_window(int what);
PAGE(window_title) extern void web_title(const char *title);
PAGE(window_fullscreen) extern int web_fullscreen(int on);
PAGE(window_cursor) extern void web_cursor(int shown);
PAGE(window_text) extern void web_text(int on);
PAGE(window_open) extern int web_open(const char *url);
PAGE(window_copy) extern int web_copy(const char *text);
/** The next thing that happened, or 0: its numbers in `i` and `f`, its words in `text`. */
PAGE(event) extern int web_event(int32_t *i, float *f, char *text, int cap);
PAGE(pad_count) extern int web_pads(int32_t *ids, int cap);
PAGE(pad_read) extern int web_pad(int id, int32_t *buttons, int32_t *axes, int32_t *type, char *name, int cap);
PAGE(pad_rumble) extern int web_pad_rumble(int id, int low, int high, int ms);
PAGE(vibrate) extern int web_vibrate(int ms);
PAGE(can_vibrate) extern int web_can_vibrate(void);
PAGE(audio_open) extern int web_audio_open(void);
/** How many more samples the sound wants now, and a piece of them. */
PAGE(audio_wants) extern int web_audio_wants(void);
PAGE(audio_put) extern void web_audio_put(const float *samples, int count);
PAGE(audio_hold) extern void web_audio_hold(int held);
PAGE(files_ask) extern void web_files_ask(int kind, const char *name, const char *pattern, int many);
PAGE(tex_new) extern int web_tex_new(int w, int h);
PAGE(tex_free) extern void web_tex_free(int id);
PAGE(tex_put) extern void web_tex_put(int id, int x, int y, int w, int h, const void *pixels, int pitch);
PAGE(target) extern void web_target(int id);
PAGE(clear) extern void web_clear(float r, float g, float b, float a);
PAGE(copy) extern void web_draw(int id, const float *src_dst, int flip, int blend, int scale, int rgba);
PAGE(geometry) extern void web_geometry(int id, const float *verts, int count, const int *idx, int idx_count, int blend, int scale);
PAGE(read) extern void web_read(int id, int x, int y, int w, int h, void *out);
PAGE(present) extern void web_present(void);

/* ---- Time ---- */
uint64_t SDL_GetTicksNS(void) { return (uint64_t)(web_now() * 1e6); }
uint64_t SDL_GetTicks(void) { return (uint64_t)web_now(); }

struct SDL_AudioStream {
  SDL_AudioStreamCallback callback;
  void *userdata;
  int held;
};
static SDL_AudioStream *s_audio;

/* the sound is asked for here, where a computer's has a thread of its own: often enough that the page never runs out */
static void feed_audio(void) {
  if (!s_audio || s_audio->held) return;
  int want = web_audio_wants();
  if (want > 0) s_audio->callback(s_audio->userdata, s_audio, want * 8, want * 8);
}

static void wait_ms(double ms) {
  double end = web_now() + ms;
  feed_audio();
  while (ms > 0.0) {
    web_wait(ms > 15.0 ? 15.0 : ms);
    feed_audio();
    ms = end - web_now();
  }
}
/* a browser's clock naps for a whole number of milliseconds at best: less than one is over before it would be */
void SDL_DelayPrecise(uint64_t ns) {
  if (ns >= 500000u) wait_ms((double)ns / 1e6);
}

/* ---- Small things ---- */
bool SDL_Init(SDL_InitFlags flags) { (void)flags; return true; }
bool SDL_InitSubSystem(SDL_InitFlags flags) { (void)flags; return true; }
void SDL_Quit(void) {}
const char *SDL_GetError(void) { return ""; }
static int s_refresh_hz = 60;
bool SDL_SetHint(const char *name, const char *value) {
  if (name && value && strcmp(name, "DP_REFRESH_HZ") == 0) {
    int hz = atoi(value);
    s_refresh_hz = (hz == 120) ? 120 : (hz == 75) ? 75 : 60;
  }
  return true;
}
const char *SDL_GetCurrentVideoDriver(void) { return "browser"; }
bool SDL_OpenURL(const char *url) { return web_open(url) != 0; }
bool SDL_SetClipboardText(const char *text) { return web_copy(text) != 0; }
SDL_SystemTheme SDL_GetSystemTheme(void) { return (SDL_SystemTheme)web_window(10); }
bool SDL_EnableScreenSaver(void) { return true; }
bool SDL_DisableScreenSaver(void) { return true; }

struct SDL_Mutex { int unused; };
SDL_Mutex *SDL_CreateMutex(void) { return (SDL_Mutex *)calloc(1, sizeof(SDL_Mutex)); }
void SDL_DestroyMutex(SDL_Mutex *mutex) { free(mutex); }
void SDL_LockMutex(SDL_Mutex *mutex) { (void)mutex; }
void SDL_UnlockMutex(SDL_Mutex *mutex) { (void)mutex; }

/* the page decides what these ask for, but for a texture's size */
static struct { SDL_PropertiesID id; int w, h, access; } s_props;
SDL_PropertiesID SDL_CreateProperties(void) { memset(&s_props, 0, sizeof s_props); return s_props.id = 1; }
void SDL_DestroyProperties(SDL_PropertiesID props) { (void)props; }
bool SDL_SetNumberProperty(SDL_PropertiesID props, const char *name, Sint64 value) {
  (void)props;
  if (!strcmp(name, "width")) s_props.w = (int)value;
  else if (!strcmp(name, "height")) s_props.h = (int)value;
  else if (!strcmp(name, "access")) s_props.access = (int)value;
  return true;
}
bool SDL_SetStringProperty(SDL_PropertiesID props, const char *name, const char *value) {
  (void)props;
  if (!strcmp(name, SDL_PROP_WINDOW_CREATE_TITLE_STRING)) web_title(value);
  return true;
}
bool SDL_SetPointerProperty(SDL_PropertiesID props, const char *name, void *value) { (void)props; (void)name; (void)value; return true; }
bool SDL_SetBooleanProperty(SDL_PropertiesID props, const char *name, bool value) { (void)props; (void)name; (void)value; return true; }

/* ---- The window, which is the page's ---- */
struct SDL_Window { int unused; };
static SDL_Window s_window;
SDL_Window *SDL_CreateWindowWithProperties(SDL_PropertiesID props) { (void)props; return &s_window; }
void SDL_DestroyWindow(SDL_Window *window) { (void)window; }
SDL_WindowID SDL_GetWindowID(SDL_Window *window) { (void)window; return 1; }
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *window) { (void)window; return web_window(9) != 0.0 ? SDL_WINDOW_FULLSCREEN : 0; }
bool SDL_GetWindowSize(SDL_Window *window, int *w, int *h) {
  (void)window;
  if (w) *w = (int)web_window(0);
  if (h) *h = (int)web_window(1);
  return true;
}
bool SDL_GetWindowSizeInPixels(SDL_Window *window, int *w, int *h) {
  (void)window;
  if (w) *w = (int)web_window(2);
  if (h) *h = (int)web_window(3);
  return true;
}
bool SDL_GetWindowPosition(SDL_Window *window, int *x, int *y) { (void)window; (void)x; (void)y; return false; }
bool SDL_GetWindowSafeArea(SDL_Window *window, SDL_Rect *rect) {
  (void)window;
  rect->x = (int)web_window(5);
  rect->y = (int)web_window(6);
  rect->w = (int)web_window(7);
  rect->h = (int)web_window(8);
  return true;
}
float SDL_GetWindowDisplayScale(SDL_Window *window) { (void)window; return (float)web_window(4); }
bool SDL_SetWindowSize(SDL_Window *window, int w, int h) { (void)window; (void)w; (void)h; return false; }
bool SDL_SetWindowTitle(SDL_Window *window, const char *title) { (void)window; web_title(title); return true; }
bool SDL_SetWindowFullscreen(SDL_Window *window, bool fullscreen) { (void)window; return web_fullscreen(fullscreen) != 0; }
bool SDL_ShowWindow(SDL_Window *window) { (void)window; return true; }

SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
SDL_DisplayID *SDL_GetDisplays(int *count) {
  SDL_DisplayID *ids = (SDL_DisplayID *)calloc(2, sizeof *ids);
  if (ids) ids[0] = 1;
  if (count) *count = ids ? 1 : 0;
  return ids;
}
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *window) { (void)window; return 1; }
SDL_DisplayID SDL_GetDisplayForPoint(const SDL_Point *point) { (void)point; return 1; }
const char *SDL_GetDisplayName(SDL_DisplayID id) { (void)id; return "Browser"; }
bool SDL_GetDisplayUsableBounds(SDL_DisplayID id, SDL_Rect *rect) {
  (void)id;
  rect->x = rect->y = 0;
  return SDL_GetWindowSize(&s_window, &rect->w, &rect->h);
}
float SDL_GetDisplayContentScale(SDL_DisplayID id) { (void)id; return (float)web_window(4); }
const SDL_DisplayMode *SDL_GetCurrentDisplayMode(SDL_DisplayID id) {
  static SDL_DisplayMode mode;
  mode.displayID = id;
  SDL_GetWindowSizeInPixels(&s_window, &mode.w, &mode.h);
  mode.pixel_density = (float)web_window(4);
  mode.refresh_rate = (float)web_window(11);
  return &mode;
}

/* ---- Drawing ---- */
struct SDL_Renderer {
  SDL_Texture *target;
  int vsync;
  int logical_w, logical_h;
  SDL_RendererLogicalPresentation logical;
  float clear[4];
};
struct SDL_Texture {
  int id, w, h;
  SDL_BlendMode blend;
  SDL_ScaleMode scale;
  Uint8 r, g, b, a;
};
static SDL_Renderer s_renderer;

SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, const char *name) {
  (void)window;
  (void)name;
  memset(&s_renderer, 0, sizeof s_renderer);
  return &s_renderer;
}
/* there's only the page's own way to draw, which SDL_CreateRenderer gives */
SDL_Renderer *SDL_CreateRendererWithProperties(SDL_PropertiesID props) { (void)props; return NULL; }
void SDL_DestroyRenderer(SDL_Renderer *renderer) { (void)renderer; }
const char *SDL_GetRendererName(SDL_Renderer *renderer) { (void)renderer; return "webgl"; }
SDL_GPUDevice *SDL_GetGPURendererDevice(SDL_Renderer *renderer) { (void)renderer; return NULL; }
SDL_FunctionPointer SDL_GL_GetProcAddress(const char *name) { (void)name; return NULL; }
void *SDL_GL_GetCurrentContext(void) { return NULL; }
bool SDL_SetRenderVSync(SDL_Renderer *renderer, int vsync) { renderer->vsync = vsync; return true; }
bool SDL_SetRenderTarget(SDL_Renderer *renderer, SDL_Texture *texture) {
  renderer->target = texture;
  web_target(texture ? texture->id : 0);
  return true;
}
bool SDL_SetRenderLogicalPresentation(SDL_Renderer *renderer, int w, int h, SDL_RendererLogicalPresentation mode) {
  renderer->logical_w = w;
  renderer->logical_h = h;
  renderer->logical = mode;
  return true;
}
/* where the logical picture is on the window, and how large each of its pixels (SDL's UpdateLogicalPresentation) */
static void logical_rect(const SDL_Renderer *renderer, SDL_FRect *out, float *sx, float *sy) {
  float pw = (float)web_window(2), ph = (float)web_window(3);
  out->x = out->y = 0.0f;
  out->w = pw;
  out->h = ph;
  *sx = *sy = 1.0f;
  float lw = (float)renderer->logical_w, lh = (float)renderer->logical_h;
  if (renderer->logical == SDL_LOGICAL_PRESENTATION_DISABLED || lw <= 0.0f || lh <= 0.0f) return;
  if (renderer->logical != SDL_LOGICAL_PRESENTATION_STRETCH) {
    float k = pw / lw < ph / lh ? pw / lw : ph / lh;
    if (renderer->logical == SDL_LOGICAL_PRESENTATION_INTEGER_SCALE) {
      k = floorf(k);
      if (k < 1.0f) k = 1.0f;
    }
    out->w = floorf(lw * k);
    out->h = floorf(lh * k);
    out->x = floorf((pw - out->w) / 2.0f);
    out->y = floorf((ph - out->h) / 2.0f);
  }
  *sx = out->w / lw;
  *sy = out->h / lh;
}
bool SDL_GetRenderLogicalPresentationRect(SDL_Renderer *renderer, SDL_FRect *rect) {
  float sx, sy;
  logical_rect(renderer, rect, &sx, &sy);
  return true;
}
bool SDL_RenderCoordinatesFromWindow(SDL_Renderer *renderer, float wx, float wy, float *x, float *y) {
  SDL_FRect at;
  float sx, sy;
  logical_rect(renderer, &at, &sx, &sy);
  *x = (wx * (float)(web_window(2) / web_window(0)) - at.x) / sx;
  *y = (wy * (float)(web_window(3) / web_window(1)) - at.y) / sy;
  return true;
}
bool SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
  renderer->clear[0] = (float)r / 255.0f;
  renderer->clear[1] = (float)g / 255.0f;
  renderer->clear[2] = (float)b / 255.0f;
  renderer->clear[3] = (float)a / 255.0f;
  return true;
}
bool SDL_SetRenderDrawBlendMode(SDL_Renderer *renderer, SDL_BlendMode mode) { (void)renderer; (void)mode; return true; }
bool SDL_RenderClear(SDL_Renderer *renderer) {
  web_clear(renderer->clear[0], renderer->clear[1], renderer->clear[2], renderer->clear[3]);
  return true;
}
bool SDL_RenderPresent(SDL_Renderer *renderer) {
  web_present();
  feed_audio();
  if (renderer->vsync) web_wait(-(double)s_refresh_hz);
  feed_audio();
  return true;
}
bool SDL_RenderTextureRotated(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_FRect *src, const SDL_FRect *dst,
                              double angle, const SDL_FPoint *center, SDL_FlipMode flip) {
  (void)angle;
  (void)center;
  if (!texture) return false;
  SDL_FRect at = { 0.0f, 0.0f, 0.0f, 0.0f };
  float sx = 1.0f, sy = 1.0f;
  if (!renderer->target) logical_rect(renderer, &at, &sx, &sy);
  float d[8];
  d[0] = src ? src->x : 0.0f;
  d[1] = src ? src->y : 0.0f;
  d[2] = src ? src->w : (float)texture->w;
  d[3] = src ? src->h : (float)texture->h;
  /* a source that reaches past its texture is cut, and its place with it, as SDL cuts it */
  float x = dst ? dst->x : 0.0f, y = dst ? dst->y : 0.0f;
  float w = dst ? dst->w : renderer->target ? (float)renderer->target->w : at.w / sx;
  float h = dst ? dst->h : renderer->target ? (float)renderer->target->h : at.h / sy;
  d[4] = at.x + x * sx;
  d[5] = at.y + y * sy;
  d[6] = w * sx;
  d[7] = h * sy;
  web_draw(texture->id, d, flip, (int)texture->blend, texture->scale,
           (int)((uint32_t)texture->r | (uint32_t)texture->g << 8 | (uint32_t)texture->b << 16 | (uint32_t)texture->a << 24));
  return true;
}
bool SDL_RenderTexture(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_FRect *src, const SDL_FRect *dst) {
  return SDL_RenderTextureRotated(renderer, texture, src, dst, 0.0, NULL, 0);
}
bool SDL_RenderGeometry(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Vertex *vertices, int count,
                        const int *indices, int index_count) {
  (void)renderer;
  web_geometry(texture ? texture->id : 0, (const float *)vertices, count, indices, index_count,
               texture ? (int)texture->blend : (int)SDL_BLENDMODE_BLEND, texture ? texture->scale : 0);
  return true;
}
SDL_Surface *SDL_RenderReadPixels(SDL_Renderer *renderer, const SDL_Rect *rect) {
  SDL_Rect r = { 0, 0, 0, 0 };
  if (rect) r = *rect;
  else if (renderer->target) { r.w = renderer->target->w; r.h = renderer->target->h; }
  else SDL_GetWindowSizeInPixels(&s_window, &r.w, &r.h);
  SDL_Surface *s = (SDL_Surface *)calloc(1, sizeof *s);
  if (!s) return NULL;
  s->format = SDL_PIXELFORMAT_RGBA32;
  s->w = r.w;
  s->h = r.h;
  s->pitch = r.w * 4;
  s->pixels = malloc((size_t)r.w * (size_t)r.h * 4u + 4u);
  if (!s->pixels) { free(s); return NULL; }
  web_read(renderer->target ? renderer->target->id : 0, r.x, r.y, r.w, r.h, s->pixels);
  return s;
}
SDL_Surface *SDL_ConvertSurface(SDL_Surface *surface, SDL_PixelFormat format) {
  (void)format;
  SDL_Surface *s = (SDL_Surface *)malloc(sizeof *s);
  if (!s) return NULL;
  *s = *surface;
  size_t n = (size_t)s->pitch * (size_t)s->h;
  s->pixels = malloc(n + 4u);
  if (!s->pixels) { free(s); return NULL; }
  memcpy(s->pixels, surface->pixels, n);
  return s;
}
void SDL_DestroySurface(SDL_Surface *surface) {
  if (surface) free(surface->pixels);
  free(surface);
}

SDL_Texture *SDL_CreateTexture(SDL_Renderer *renderer, SDL_PixelFormat format, SDL_TextureAccess access, int w, int h) {
  (void)renderer;
  (void)format;
  (void)access;
  if (w <= 0 || h <= 0) return NULL;
  SDL_Texture *t = (SDL_Texture *)calloc(1, sizeof *t);
  if (!t) return NULL;
  t->id = web_tex_new(w, h);
  if (!t->id) { free(t); return NULL; }
  t->w = w;
  t->h = h;
  t->blend = SDL_BLENDMODE_BLEND;
  t->scale = SDL_SCALEMODE_LINEAR;
  t->r = t->g = t->b = t->a = 255;
  return t;
}
SDL_Texture *SDL_CreateTextureWithProperties(SDL_Renderer *renderer, SDL_PropertiesID props) {
  (void)props;
  return SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, s_props.access, s_props.w, s_props.h);
}
void SDL_DestroyTexture(SDL_Texture *texture) {
  if (!texture) return;
  web_tex_free(texture->id);
  free(texture);
}
bool SDL_UpdateTexture(SDL_Texture *texture, const SDL_Rect *rect, const void *pixels, int pitch) {
  web_tex_put(texture->id, rect ? rect->x : 0, rect ? rect->y : 0, rect ? rect->w : texture->w, rect ? rect->h : texture->h,
              pixels, pitch);
  return true;
}
bool SDL_SetTextureBlendMode(SDL_Texture *texture, SDL_BlendMode mode) { texture->blend = mode; return true; }
bool SDL_GetTextureBlendMode(SDL_Texture *texture, SDL_BlendMode *mode) { *mode = texture->blend; return true; }
bool SDL_SetTextureScaleMode(SDL_Texture *texture, SDL_ScaleMode mode) { texture->scale = mode; return true; }
bool SDL_SetTextureAlphaMod(SDL_Texture *texture, Uint8 alpha) { texture->a = alpha; return true; }
bool SDL_GetTextureAlphaMod(SDL_Texture *texture, Uint8 *alpha) { *alpha = texture->a; return true; }
bool SDL_SetTextureColorMod(SDL_Texture *texture, Uint8 r, Uint8 g, Uint8 b) {
  texture->r = r;
  texture->g = g;
  texture->b = b;
  return true;
}

/* ---- What was pressed ---- */
#define PUSHED 64
static SDL_Event s_pushed[PUSHED];
static int s_pushed_at, s_pushed_count;
static bool s_keys[SDL_SCANCODE_COUNT];
static SDL_MouseButtonFlags s_buttons;
static float s_mouse_x, s_mouse_y;
static SDL_EventFilter s_watch;
static void *s_watch_userdata;
/* an event's words stay until the launcher has read all there is, as SDL's do: it pushes some back to read again */
static char s_words[32][1024];
static int s_word;
static SDL_DialogFileCallback s_dialog;
static void *s_dialog_userdata;
static char *s_picked[129];
static int s_picked_count;

#define WEB_FILE_PICKED 1 /* a file the player picked, its path in the words */
#define WEB_FILES_END 2   /* and the last of them */

static void dialog_end(void) {
  SDL_DialogFileCallback callback = s_dialog;
  s_dialog = NULL;
  s_picked[s_picked_count] = NULL;
  if (callback) callback(s_dialog_userdata, (const char *const *)s_picked, -1);
  while (s_picked_count) free(s_picked[--s_picked_count]);
}

static bool next_event(SDL_Event *ev) {
  for (;;) {
    int32_t i[4] = { 0 };
    float f[4] = { 0 };
    char *words = s_words[s_word];
    words[0] = '\0';
    int type = web_event(i, f, words, (int)sizeof s_words[0]);
    if (!type) return false;
    if (type == WEB_FILE_PICKED) {
      if (s_picked_count < 128) s_picked[s_picked_count++] = strdup(words);
      continue;
    }
    if (type == WEB_FILES_END) {
      dialog_end();
      continue;
    }
    memset(ev, 0, sizeof *ev);
    ev->type = (uint32_t)type;
    ev->common.timestamp = SDL_GetTicksNS();
    switch (ev->type) {
      case SDL_EVENT_KEY_DOWN:
      case SDL_EVENT_KEY_UP:
        ev->key.scancode = i[0];
        ev->key.key = (SDL_Keycode)i[1];
        ev->key.mod = (SDL_Keymod)i[2];
        ev->key.repeat = i[3] != 0;
        ev->key.down = ev->type == SDL_EVENT_KEY_DOWN;
        if (i[0] > 0 && i[0] < SDL_SCANCODE_COUNT) s_keys[i[0]] = ev->key.down;
        break;
      case SDL_EVENT_TEXT_INPUT:
        ev->text.text = words;
        s_word = (s_word + 1) % 32;
        break;
      case SDL_EVENT_DROP_FILE:
        ev->drop.data = words;
        s_word = (s_word + 1) % 32;
        break;
      case SDL_EVENT_MOUSE_MOTION:
        ev->motion.which = i[1] ? SDL_TOUCH_MOUSEID : 0;
        s_mouse_x = ev->motion.x = f[0];
        s_mouse_y = ev->motion.y = f[1];
        ev->motion.xrel = f[2];
        ev->motion.yrel = f[3];
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        ev->button.which = i[1] ? SDL_TOUCH_MOUSEID : 0;
        ev->button.button = (Uint8)i[0];
        ev->button.down = ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        s_mouse_x = ev->button.x = f[0];
        s_mouse_y = ev->button.y = f[1];
        if (ev->button.down) s_buttons |= 1u << (i[0] - 1);
        else s_buttons &= ~(1u << (i[0] - 1));
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        ev->wheel.x = f[0];
        ev->wheel.y = f[1];
        break;
      case SDL_EVENT_FINGER_DOWN:
      case SDL_EVENT_FINGER_MOTION:
      case SDL_EVENT_FINGER_UP:
      case SDL_EVENT_FINGER_CANCELED:
        ev->tfinger.touchID = 1;
        ev->tfinger.fingerID = (SDL_FingerID)(uint32_t)i[0];
        ev->tfinger.x = f[0];
        ev->tfinger.y = f[1];
        break;
      case SDL_EVENT_GAMEPAD_ADDED:
      case SDL_EVENT_GAMEPAD_REMOVED:
        ev->gdevice.which = (SDL_JoystickID)i[0];
        break;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        ev->gbutton.which = (SDL_JoystickID)i[0];
        ev->gbutton.button = (Uint8)i[1];
        ev->gbutton.down = true;
        break;
      case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        ev->gaxis.which = (SDL_JoystickID)i[0];
        ev->gaxis.axis = (Uint8)i[1];
        ev->gaxis.value = (Sint16)i[2];
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        /* a browser doesn't tell of a key let go elsewhere */
        memset(s_keys, 0, sizeof s_keys);
        s_buttons = 0;
        ev->window.windowID = 1;
        break;
      default:
        ev->window.windowID = 1;
        break;
    }
    if (s_watch) s_watch(s_watch_userdata, ev);
    return true;
  }
}
bool SDL_PollEvent(SDL_Event *event) {
  if (s_pushed_count) {
    *event = s_pushed[s_pushed_at];
    s_pushed_at = (s_pushed_at + 1) % PUSHED;
    s_pushed_count--;
    return true;
  }
  return next_event(event);
}
bool SDL_PushEvent(SDL_Event *event) {
  if (s_pushed_count == PUSHED) return false;
  s_pushed[(s_pushed_at + s_pushed_count++) % PUSHED] = *event;
  return true;
}
/* an event the launcher only waits for stays to be read */
bool SDL_WaitEventTimeout(SDL_Event *event, int timeout_ms) {
  double end = web_now() + timeout_ms;
  for (;;) {
    SDL_Event ev;
    if (s_pushed_count) {
      if (event) return SDL_PollEvent(event);
      return true;
    }
    if (next_event(&ev)) {
      if (event) *event = ev;
      else SDL_PushEvent(&ev);
      return true;
    }
    double left = end - web_now();
    if (left <= 0.0) return false;
    wait_ms(left > 15.0 ? 15.0 : left);
  }
}
bool SDL_AddEventWatch(SDL_EventFilter filter, void *userdata) {
  s_watch = filter;
  s_watch_userdata = userdata;
  return true;
}
void SDL_RemoveEventWatch(SDL_EventFilter filter, void *userdata) { (void)filter; (void)userdata; s_watch = NULL; }
const bool *SDL_GetKeyboardState(int *count) {
  if (count) *count = SDL_SCANCODE_COUNT;
  return s_keys;
}
SDL_MouseButtonFlags SDL_GetMouseState(float *x, float *y) {
  if (x) *x = s_mouse_x;
  if (y) *y = s_mouse_y;
  return s_buttons;
}
bool SDL_ShowCursor(void) { web_cursor(1); return true; }
bool SDL_HideCursor(void) { web_cursor(0); return true; }
bool SDL_StartTextInput(SDL_Window *window) { (void)window; web_text(1); return true; }
bool SDL_StopTextInput(SDL_Window *window) { (void)window; web_text(0); return true; }

/* ---- Controllers: the page numbers them from 1 ---- */
struct SDL_Gamepad {
  int id;
  int32_t buttons, type;
  int32_t axes[6];
  char name[128];
};
static void pad_look(SDL_Gamepad *pad) {
  pad->buttons = 0;
  memset(pad->axes, 0, sizeof pad->axes);
  (void)web_pad(pad->id, &pad->buttons, pad->axes, &pad->type, pad->name, (int)sizeof pad->name);
}
SDL_JoystickID *SDL_GetGamepads(int *count) {
  SDL_JoystickID *ids = (SDL_JoystickID *)calloc(17, sizeof *ids);
  int n = ids ? web_pads((int32_t *)ids, 16) : 0;
  if (count) *count = n;
  return ids;
}
SDL_Gamepad *SDL_OpenGamepad(SDL_JoystickID id) {
  SDL_Gamepad *pad = (SDL_Gamepad *)calloc(1, sizeof *pad);
  if (!pad) return NULL;
  pad->id = (int)id;
  pad_look(pad);
  return pad;
}
void SDL_CloseGamepad(SDL_Gamepad *pad) { free(pad); }
const char *SDL_GetGamepadName(SDL_Gamepad *pad) { return pad ? pad->name : NULL; }
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad *pad) { return pad ? pad->type : 0; }
bool SDL_SetGamepadPlayerIndex(SDL_Gamepad *pad, int index) { (void)pad; (void)index; return true; }
bool SDL_GetGamepadButton(SDL_Gamepad *pad, SDL_GamepadButton button) {
  if (!pad) return false;
  pad_look(pad);
  return (pad->buttons >> button & 1) != 0;
}
Sint16 SDL_GetGamepadAxis(SDL_Gamepad *pad, SDL_GamepadAxis axis) {
  if (!pad || axis < 0 || axis > 5) return 0;
  pad_look(pad);
  return (Sint16)pad->axes[axis];
}
bool SDL_RumbleGamepad(SDL_Gamepad *pad, Uint16 low, Uint16 high, Uint32 ms) {
  return pad && web_pad_rumble(pad->id, low, high, (int)ms) != 0;
}
struct SDL_Haptic { int unused; };
static SDL_Haptic s_haptic;
SDL_HapticID *SDL_GetHaptics(int *count) {
  SDL_HapticID *ids = (SDL_HapticID *)calloc(2, sizeof *ids);
  int n = ids && web_can_vibrate() ? 1 : 0;
  if (n) ids[0] = 1;
  if (count) *count = n;
  return ids;
}
const char *SDL_GetHapticNameForID(SDL_HapticID id) { (void)id; return "VIBRATOR_SERVICE"; }
SDL_Haptic *SDL_OpenHaptic(SDL_HapticID id) { (void)id; return &s_haptic; }
void SDL_CloseHaptic(SDL_Haptic *haptic) { (void)haptic; }
bool SDL_InitHapticRumble(SDL_Haptic *haptic) { (void)haptic; return true; }
bool SDL_PlayHapticRumble(SDL_Haptic *haptic, float strength, Uint32 ms) {
  (void)haptic;
  return strength > 0.0f && web_vibrate((int)ms) != 0;
}

/* ---- Sound ---- */
bool SDL_GetAudioDeviceFormat(uint32_t device, SDL_AudioSpec *spec, int *frames) {
  (void)device;
  spec->format = SDL_AUDIO_F32;
  spec->channels = 2;
  spec->freq = web_audio_open();
  if (frames) *frames = 1024;
  return spec->freq > 0;
}
SDL_AudioStream *SDL_OpenAudioDeviceStream(uint32_t device, const SDL_AudioSpec *spec, SDL_AudioStreamCallback callback, void *userdata) {
  (void)device;
  (void)spec;
  SDL_AudioStream *stream = (SDL_AudioStream *)calloc(1, sizeof *stream);
  if (!stream) return NULL;
  stream->callback = callback;
  stream->userdata = userdata;
  stream->held = 1;
  s_audio = stream;
  return stream;
}
bool SDL_PutAudioStreamData(SDL_AudioStream *stream, const void *data, int bytes) {
  (void)stream;
  web_audio_put((const float *)data, bytes / 8);
  return true;
}
bool SDL_PauseAudioStreamDevice(SDL_AudioStream *stream) { stream->held = 1; web_audio_hold(1); return true; }
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *stream) { stream->held = 0; web_audio_hold(0); return true; }
void SDL_DestroyAudioStream(SDL_AudioStream *stream) {
  if (s_audio == stream) s_audio = NULL;
  free(stream);
}

/* ---- Files the player picks: the page asks, and tells of them as events ---- */
static void ask(SDL_DialogFileCallback callback, void *userdata, int kind, const char *name, const char *pattern, bool many) {
  s_dialog = callback;
  s_dialog_userdata = userdata;
  web_files_ask(kind, name ? name : "", pattern ? pattern : "", many);
}
void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window,
                            const SDL_DialogFileFilter *filters, int count, const char *location, bool many) {
  (void)window;
  (void)location;
  ask(callback, userdata, 0, NULL, count ? filters[0].pattern : NULL, many);
}
void SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window, const char *location, bool many) {
  (void)window;
  (void)location;
  ask(callback, userdata, 1, NULL, NULL, many);
}
void SDL_ShowSaveFileDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window,
                            const SDL_DialogFileFilter *filters, int count, const char *location) {
  (void)window;
  ask(callback, userdata, 2, location, count ? filters[0].pattern : NULL, false);
}
