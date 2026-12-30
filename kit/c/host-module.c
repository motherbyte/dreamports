// A game's own WebAssembly module, turned into C by wasm2c, on a computer (host-module.h): each of the few functions the
// page calls a game by goes into the module, its addresses turned into pointers into the module's memory, each
// checked to be inside it. What WebAssembly stops a game for, a read or write outside its memory, a function of the
// original with no C yet, stops it here too, by the runtime's own unwinding (wasm_rt_impl_try), and kit_host_problem()
// says why, as the page says it; nothing of the game runs after. Built only for a computer, with what the build made
// beside the module's C (module-names.h), and never with the game's own C or the kit's, which are in the module.

// the system's own sigsetjmp, which the runtime unwinds a stopped game with, and plain C11 leaves out
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "host-module.h"
#include "host.h"
#include "page.h"
#include "module-names.h"
#include "wasm-rt-exceptions.h"
#include "wasm-rt-impl.h"

#include <stdio.h>
#include <string.h>
#if !defined(_WIN32)
#include <signal.h>
#endif

static MODULE_INSTANCE game;
// not started yet, running, or stopped for good
static enum { WAITING, RUNNING, STOPPED } state;
// the function of the original the game last called with no C for it, if that's why it stopped
static char missing[256];

#if !defined(_WIN32)
// Restrict wasm-rt's process-wide SIGSEGV/SIGBUS trap handler to threads actively inside a module call,
// and restore whatever handlers existed before wasm_rt_init() when shutting down.
static struct sigaction prev_sigsegv;
static struct sigaction prev_sigbus;
static struct sigaction wasm_sigsegv;
static struct sigaction wasm_sigbus;
static int sig_wrapped;
static WASM_RT_THREAD_LOCAL volatile sig_atomic_t in_wasm_call;

static void dp_wasm_sig_wrapper(int sig, siginfo_t *si, void *ucontext) {
  if (in_wasm_call > 0) {
    const struct sigaction *wa = (sig == SIGBUS) ? &wasm_sigbus : &wasm_sigsegv;
    if ((wa->sa_flags & SA_SIGINFO) && wa->sa_sigaction) {
      wa->sa_sigaction(sig, si, ucontext);
      return;
    }
    if (wa->sa_handler && wa->sa_handler != SIG_DFL && wa->sa_handler != SIG_IGN) {
      wa->sa_handler(sig);
      return;
    }
  }
  const struct sigaction *prev = (sig == SIGBUS) ? &prev_sigbus : &prev_sigsegv;
  if ((prev->sa_flags & SA_SIGINFO) && prev->sa_sigaction) {
    prev->sa_sigaction(sig, si, ucontext);
    return;
  }
  if (prev->sa_handler && prev->sa_handler != SIG_DFL && prev->sa_handler != SIG_IGN) {
    prev->sa_handler(sig);
    return;
  }
  struct sigaction dfl;
  memset(&dfl, 0, sizeof dfl);
  dfl.sa_handler = SIG_DFL;
  sigemptyset(&dfl.sa_mask);
  (void)sigaction(sig, &dfl, NULL);
  raise(sig);
}

static void save_prev_signals(void) {
  memset(&prev_sigsegv, 0, sizeof prev_sigsegv);
  memset(&prev_sigbus, 0, sizeof prev_sigbus);
  (void)sigaction(SIGSEGV, NULL, &prev_sigsegv);
  (void)sigaction(SIGBUS, NULL, &prev_sigbus);
}

static void wrap_wasm_signals(void) {
  memset(&wasm_sigsegv, 0, sizeof wasm_sigsegv);
  memset(&wasm_sigbus, 0, sizeof wasm_sigbus);
  if (sigaction(SIGSEGV, NULL, &wasm_sigsegv) != 0 ||
      sigaction(SIGBUS, NULL, &wasm_sigbus) != 0) {
    return;
  }
  if (!(wasm_sigsegv.sa_flags & SA_SIGINFO) || wasm_sigsegv.sa_sigaction == dp_wasm_sig_wrapper) {
    return;
  }
  struct sigaction sa_segv;
  memset(&sa_segv, 0, sizeof sa_segv);
  sa_segv.sa_flags = wasm_sigsegv.sa_flags | SA_SIGINFO;
  sigemptyset(&sa_segv.sa_mask);
  sa_segv.sa_sigaction = dp_wasm_sig_wrapper;

  struct sigaction sa_bus;
  memset(&sa_bus, 0, sizeof sa_bus);
  sa_bus.sa_flags = wasm_sigbus.sa_flags | SA_SIGINFO;
  sigemptyset(&sa_bus.sa_mask);
  sa_bus.sa_sigaction = dp_wasm_sig_wrapper;

  if (sigaction(SIGSEGV, &sa_segv, NULL) == 0 && sigaction(SIGBUS, &sa_bus, NULL) == 0) {
    sig_wrapped = 1;
  }
}

static void restore_prev_signals(void) {
  if (!sig_wrapped) return;
  (void)sigaction(SIGSEGV, &prev_sigsegv, NULL);
  (void)sigaction(SIGBUS, &prev_sigbus, NULL);
  sig_wrapped = 0;
}

#define WASM_CALL_BEGIN() volatile sig_atomic_t dp_prev_in_wasm = in_wasm_call; in_wasm_call = dp_prev_in_wasm + 1
#define WASM_CALL_END()   (in_wasm_call = dp_prev_in_wasm)
#else
#define WASM_CALL_BEGIN() ((void)0)
#define WASM_CALL_END()   ((void)0)
#endif

static void stop(wasm_rt_trap_t trap) {
  state = STOPPED;
  if (missing[0]) {
    char what[sizeof missing + 64];
    snprintf(what, sizeof what, "The game called %s, which has no code in it yet", missing);
    kit_host_said(what, "", 0);
  } else kit_host_said("The game stopped", wasm_rt_strerror(trap), 0);
}
static void unsupported(const char *name) {
  state = STOPPED;
  kit_host_said("The game's module has nothing the program can call it by", name, 0);
}

int kit_module_stopped(void) { return state == STOPPED; }

void kit_module_shutdown(void) {
  if (state != WAITING) {
#ifdef MODULE_FREE
    MODULE_FREE(&game);
#endif
    memset(&game, 0, sizeof game);
  }
  if (wasm_rt_is_initialized()) wasm_rt_free();
#if !defined(_WIN32)
  restore_prev_signals();
  in_wasm_call = 0;
#endif
  state = WAITING;
  missing[0] = '\0';
}

// the runtime and the module, made ready the first time a function is called
static int ready(void) {
  if (state != WAITING) return state == RUNNING;
#if !defined(_WIN32)
  save_prev_signals();
#endif
  wasm_rt_init();
#if !defined(_WIN32)
  wrap_wasm_signals();
#endif
  WASM_CALL_BEGIN();
  wasm_rt_trap_t trap = wasm_rt_impl_try();
  if (trap) {
    WASM_CALL_END();
    stop(trap);
    return 0;
  }
  MODULE_INSTANTIATE(&game);
  WASM_CALL_END();
  state = RUNNING;
  return 1;
}

// Where every call into the module starts: a game that stopped does nothing more, and one that stops in this call comes
// back here, with `fallback` given back to the caller. The runtime's unwinding comes back to the function this is in,
// so each function has its own.
#define ENTER(fallback)                         \
  if (!ready()) return fallback;                \
  WASM_CALL_BEGIN();                            \
  wasm_rt_trap_t trap = wasm_rt_impl_try();     \
  if (trap) {                                   \
    WASM_CALL_END();                            \
    stop(trap);                                 \
    return fallback;                            \
  }

#define LEAVE_VOID()                            \
  do {                                          \
    WASM_CALL_END();                            \
    return;                                     \
  } while (0)

#define LEAVE_VAL(type, expr)                   \
  do {                                          \
    type dp_ret_ = (expr);                      \
    WASM_CALL_END();                            \
    return dp_ret_;                             \
  } while (0)

// `bytes` of the module's memory from address `at`, or NULL with the game stopped when they aren't all inside it
static uint8_t *inside(uint32_t at, uint64_t bytes) {
  wasm_rt_memory_t *memory = MODULE_MEMORY(&game);
  if ((uint64_t)at > memory->size || bytes > memory->size - at) {
    stop(WASM_RT_TRAP_OOB);
    return NULL;
  }
  return memory->data + at;
}

const uint8_t *kit_module_memory(uint32_t at, uint32_t size) {
  if (state == WAITING || (uint64_t)at > MODULE_MEMORY(&game)->size || size > MODULE_MEMORY(&game)->size - at) return NULL;
  return MODULE_MEMORY(&game)->data + at;
}

// The game's whole state between two frames: the module's own values, then its memory. What the runtime keeps of the
// memory, where it is and how much of it there is, is kept aside while a program writes the parts back, as the memory
// may have grown and moved since they were copied.
static wasm_rt_memory_t memory_now;
int kit_module_state(kit_module_part *parts, int most) {
  if (state == WAITING || most < 2) return 0;
  memory_now = *MODULE_MEMORY(&game);
  parts[0].bytes = (uint8_t *)&game;
  parts[0].size = sizeof game;
  parts[1].bytes = memory_now.data;
  parts[1].size = memory_now.size;
  return 2;
}
void kit_module_state_back(void) {
  if (state == WAITING) return;
  *MODULE_MEMORY(&game) = memory_now;
  state = RUNNING;
  missing[0] = '\0';
}

void kit_module_missing(const char *name) {
  snprintf(missing, sizeof missing, "%s", name);
  wasm_rt_trap(WASM_RT_TRAP_UNREACHABLE);
}
// the save memory, read and kept by the host as the page keeps it (page.h), from the module's memory
void kit_module_save_read(uint32_t at, uint32_t size) {
  wasm_rt_memory_t *memory = MODULE_MEMORY(&game);
  if ((uint64_t)at + size > memory->size) wasm_rt_trap(WASM_RT_TRAP_OOB);
  host_save_read(memory->data + at, size);
}
void kit_module_save_write(uint32_t at, uint32_t size) {
  wasm_rt_memory_t *memory = MODULE_MEMORY(&game);
  if ((uint64_t)at + size > memory->size) wasm_rt_trap(WASM_RT_TRAP_OOB);
  host_save_write(memory->data + at, size);
}
void kit_module_unlock(uint32_t at, uint32_t size) {
  wasm_rt_memory_t *memory = MODULE_MEMORY(&game);
  if ((uint64_t)at > memory->size || size > memory->size - at) wasm_rt_trap(WASM_RT_TRAP_OOB);
  host_unlock((const char *)(memory->data + at), size);
}
uint32_t kit_module_optional_size(uint32_t slot) {
  return host_optional_size(slot);
}
uint32_t kit_module_optional_read(uint32_t slot, uint32_t offset, uint32_t at, uint32_t size) {
  wasm_rt_memory_t *memory = MODULE_MEMORY(&game);
  if ((uint64_t)at > memory->size || (uint64_t)size > memory->size - at) wasm_rt_trap(WASM_RT_TRAP_OOB);
  if (!size) return 0u;
  return host_optional_read(slot, offset, memory->data + at, size);
}

// --- what the page calls, each into the module, or saying the module has no such function ----------------------------

uint8_t *dp_rom(uint32_t size) {
#ifdef MODULE_dp_rom
  ENTER(NULL)
  LEAVE_VAL(uint8_t *, inside(MODULE_dp_rom(&game, size), size));
#else
  (void)size;
  unsupported("dp_rom");
  return NULL;
#endif
}

char *dp_start_point(uint32_t size) {
#ifdef MODULE_dp_start_point
  ENTER(NULL)
  LEAVE_VAL(char *, (char *)inside(MODULE_dp_start_point(&game, size), size));
#else
  (void)size;
  unsupported("dp_start_point");
  return NULL;
#endif
}

void dp_start(void) {
#ifdef MODULE_dp_start
  ENTER()
  MODULE_dp_start(&game);
  LEAVE_VOID();
#else
  unsupported("dp_start");
#endif
}

void dp_step(uint32_t buttons) {
#ifdef MODULE_dp_step
  ENTER()
  MODULE_dp_step(&game, buttons);
  LEAVE_VOID();
#else
  (void)buttons;
  unsupported("dp_step");
#endif
}

int dp_width(void) {
#ifdef MODULE_dp_width
  ENTER(0)
  LEAVE_VAL(int, (int)MODULE_dp_width(&game));
#else
  unsupported("dp_width");
  return 0;
#endif
}

int dp_height(void) {
#ifdef MODULE_dp_height
  ENTER(0)
  LEAVE_VAL(int, (int)MODULE_dp_height(&game));
#else
  unsupported("dp_height");
  return 0;
#endif
}

uint32_t *dp_draw(void) {
#if defined(MODULE_dp_draw) && defined(MODULE_dp_width) && defined(MODULE_dp_height)
  ENTER(NULL)
  uint32_t at = MODULE_dp_draw(&game);
  uint64_t words = (uint64_t)MODULE_dp_width(&game) * MODULE_dp_height(&game);
  LEAVE_VAL(uint32_t *, (uint32_t *)inside(at, words * 4));
#else
  unsupported("dp_draw");
  return NULL;
#endif
}

int dp_sound_render_max(void) {
#ifdef MODULE_dp_sound_render_max
  ENTER(0)
  LEAVE_VAL(int, (int)MODULE_dp_sound_render_max(&game));
#else
  unsupported("dp_sound_render_max");
  return 0;
#endif
}

float *dp_sound_render(int count) {
#if defined(MODULE_dp_sound_render) && defined(MODULE_dp_sound_render_max)
  ENTER(NULL)
  uint32_t at = MODULE_dp_sound_render(&game, (uint32_t)count);
  // the left samples, then the right ones as many words on as the most one call makes
  LEAVE_VAL(float *, (float *)inside(at, (uint64_t)MODULE_dp_sound_render_max(&game) * 2 * sizeof(float)));
#else
  (void)count;
  unsupported("dp_sound_render");
  return NULL;
#endif
}

// where the console's touched screen is touched (kit.c), which a module without it takes as nothing, as the page does
void dp_touch(int x, int y, int down) {
#ifdef MODULE_dp_touch
  ENTER()
  MODULE_dp_touch(&game, (uint32_t)x, (uint32_t)y, (uint32_t)down);
  LEAVE_VOID();
#else
  (void)x;
  (void)y;
  (void)down;
#endif
}

// the Game Boy Advance's: the buttons the next frame's V-blank finds held, and how its sound is mixed
void dp_vblank_keys(uint32_t keys) {
#ifdef MODULE_dp_vblank_keys
  ENTER()
  MODULE_dp_vblank_keys(&game, keys);
  LEAVE_VOID();
#else
  (void)keys;
  unsupported("dp_vblank_keys");
#endif
}

void dp_sound_output(int rate, int raw) {
#ifdef MODULE_dp_sound_output
  ENTER()
  MODULE_dp_sound_output(&game, (uint32_t)rate, (uint32_t)raw);
  LEAVE_VOID();
#else
  (void)rate;
  (void)raw;
  unsupported("dp_sound_output");
#endif
}

int dp_sound_running(void) {
#ifdef MODULE_dp_sound_running
  ENTER(0)
  LEAVE_VAL(int, (int)MODULE_dp_sound_running(&game));
#else
  return 0;
#endif
}

uint8_t *dp_vram(void) {
#ifdef MODULE_dp_vram
  ENTER(NULL)
  LEAVE_VAL(uint8_t *, inside(MODULE_dp_vram(&game), 0x18000u));
#else
  return NULL;
#endif
}

uint16_t *dp_pal(void) {
#ifdef MODULE_dp_pal
  ENTER(NULL)
  LEAVE_VAL(uint16_t *, (uint16_t *)(void *)inside(MODULE_dp_pal(&game), 0x400u));
#else
  return NULL;
#endif
}

uint16_t *dp_oam(void) {
#ifdef MODULE_dp_oam
  ENTER(NULL)
  LEAVE_VAL(uint16_t *, (uint16_t *)(void *)inside(MODULE_dp_oam(&game), 0x400u));
#else
  return NULL;
#endif
}

uint16_t *dp_io(void) {
#ifdef MODULE_dp_io
  ENTER(NULL)
  LEAVE_VAL(uint16_t *, (uint16_t *)(void *)inside(MODULE_dp_io(&game), 0x58u));
#else
  return NULL;
#endif
}

int kit_module_has_video_state(void) {
#if defined(MODULE_dp_vram) && defined(MODULE_dp_pal) && defined(MODULE_dp_oam) && defined(MODULE_dp_io)
  return 1;
#else
  return 0;
#endif
}

// a console whose games come on discs: what the host tells the game of its disc, and gives it of its sectors
// (host-disc.c, disc.c)
static uint32_t disc_sector_size = 2352;
void dp_disc(int kind, uint32_t count, uint32_t second_layer) {
  disc_sector_size = kind == 1 ? 2352 : 2048;
#ifdef MODULE_dp_disc
  ENTER()
  MODULE_dp_disc(&game, (uint32_t)kind, count, second_layer);
  LEAVE_VOID();
#else
  (void)count;
  (void)second_layer;
  unsupported("dp_disc");
#endif
}

void dp_disc_track(int number, int type, uint32_t first, uint32_t pregap, uint32_t count) {
#ifdef MODULE_dp_disc_track
  ENTER()
  MODULE_dp_disc_track(&game, (uint32_t)number, (uint32_t)type, first, pregap, count);
  LEAVE_VOID();
#else
  (void)number;
  (void)type;
  (void)first;
  (void)pregap;
  (void)count;
  unsupported("dp_disc_track");
#endif
}

uint32_t dp_disc_wanted(void) {
#ifdef MODULE_dp_disc_wanted
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_disc_wanted(&game));
#else
  unsupported("dp_disc_wanted");
  return 0;
#endif
}

uint32_t dp_disc_wanted_lba(void) {
#ifdef MODULE_dp_disc_wanted_lba
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_disc_wanted_lba(&game));
#else
  unsupported("dp_disc_wanted_lba");
  return 0;
#endif
}

uint8_t *dp_disc_buffer(void) {
#if defined(MODULE_dp_disc_buffer) && defined(MODULE_dp_disc_wanted)
  ENTER(NULL)
  // room for what's wanted, a CD's or a DVD's sectors at most
  uint64_t bytes = (uint64_t)MODULE_dp_disc_wanted(&game) * disc_sector_size;
  LEAVE_VAL(uint8_t *, inside(MODULE_dp_disc_buffer(&game), bytes));
#else
  unsupported("dp_disc_buffer");
  return NULL;
#endif
}

void dp_disc_have(void) {
#ifdef MODULE_dp_disc_have
  ENTER()
  MODULE_dp_disc_have(&game);
  LEAVE_VOID();
#else
  unsupported("dp_disc_have");
#endif
}

// each frame's draw list and sound list, on a console whose kit keeps them (kit/ps2/c/ps2.c, kit/psp/c/psp.c)
uint32_t dp_draw_list(void) {
#ifdef MODULE_dp_draw_list
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_draw_list(&game));
#else
  return 0;
#endif
}

// what the first player's two motors are doing, packed small in the low byte and large in the next (kit/ps2/c/pad.c)
uint32_t dp_rumble(void) {
#ifdef MODULE_dp_rumble
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_rumble(&game));
#else
  return 0;
#endif
}

uint32_t dp_draw_list_count(void) {
#ifdef MODULE_dp_draw_list_count
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_draw_list_count(&game));
#else
  return 0;
#endif
}

uint32_t dp_sound_list(void) {
#ifdef MODULE_dp_sound_list
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_sound_list(&game));
#else
  return 0;
#endif
}

uint32_t dp_sound_list_count(void) {
#ifdef MODULE_dp_sound_list_count
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_sound_list_count(&game));
#else
  return 0;
#endif
}

int kit_module_has_draw_list(void) {
#ifdef MODULE_dp_draw_list
  return 1;
#else
  return 0;
#endif
}

int kit_module_has_rumble(void) {
#ifdef MODULE_dp_rumble
  return 1;
#else
  return 0;
#endif
}

int kit_module_has_sound_list(void) {
#if defined(MODULE_dp_sound_list) && defined(MODULE_dp_sound_list_count) && defined(MODULE_dp_sound_heard) && defined(MODULE_dp_sound_heard_count)
  return 1;
#else
  return 0;
#endif
}

int kit_module_has_memory_cards(void) {
#if defined(MODULE_dp_memory_cards_changes) && defined(MODULE_dp_memory_cards) && defined(MODULE_dp_memory_cards_size)
  return 1;
#else
  return 0;
#endif
}

const uint8_t *dp_draw_list_bytes(void) {
#if defined(MODULE_dp_draw_list_bytes) && defined(MODULE_dp_draw_list_size)
  ENTER(NULL)
  uint32_t size = MODULE_dp_draw_list_size(&game);
  if (size == 0xFFFFFFFFu) {
    WASM_CALL_END();
    return NULL;
  }
  uint32_t at = MODULE_dp_draw_list_bytes(&game);
  LEAVE_VAL(const uint8_t *, size ? inside(at, size) : (const uint8_t *)"");
#else
  return NULL;
#endif
}

uint32_t dp_draw_list_size(void) {
#ifdef MODULE_dp_draw_list_size
  ENTER(0xFFFFFFFFu)
  LEAVE_VAL(uint32_t, MODULE_dp_draw_list_size(&game));
#else
  return 0xFFFFFFFFu;
#endif
}

const int16_t *dp_sound_heard(void) {
#if defined(MODULE_dp_sound_heard) && defined(MODULE_dp_sound_heard_count)
  ENTER(NULL)
  uint32_t pairs = MODULE_dp_sound_heard_count(&game);
  if (!pairs) {
    WASM_CALL_END();
    return NULL;
  }
  LEAVE_VAL(const int16_t *, (const int16_t *)(const void *)inside(MODULE_dp_sound_heard(&game), (uint64_t)pairs * 4));
#else
  return NULL;
#endif
}

uint32_t dp_sound_heard_count(void) {
#ifdef MODULE_dp_sound_heard_count
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_sound_heard_count(&game));
#else
  return 0;
#endif
}

uint32_t dp_memory_cards_changes(void) {
#ifdef MODULE_dp_memory_cards_changes
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_memory_cards_changes(&game));
#else
  return 0;
#endif
}

const uint8_t *dp_memory_cards(void) {
#if defined(MODULE_dp_memory_cards) && defined(MODULE_dp_memory_cards_size)
  ENTER(NULL)
  uint32_t size = MODULE_dp_memory_cards_size(&game);
  if (!size) {
    WASM_CALL_END();
    return (const uint8_t *)"";
  }
  LEAVE_VAL(const uint8_t *, inside(MODULE_dp_memory_cards(&game), size));
#else
  return NULL;
#endif
}

uint32_t dp_memory_cards_size(void) {
#ifdef MODULE_dp_memory_cards_size
  ENTER(0)
  LEAVE_VAL(uint32_t, MODULE_dp_memory_cards_size(&game));
#else
  return 0;
#endif
}

uint8_t *dp_console_memory(uint32_t memory, uint32_t address, uint32_t bytes) {
#ifdef MODULE_dp_console_memory
  ENTER(NULL)
  uint32_t at = MODULE_dp_console_memory(&game, memory, address, bytes);
  LEAVE_VAL(uint8_t *, at ? inside(at, bytes) : NULL);
#else
  (void)memory;
  (void)address;
  (void)bytes;
  return NULL;
#endif
}

void kit_module_time_ask(uint32_t frame, uint32_t most) {
#ifdef MODULE_dp_time_ask
  ENTER()
  MODULE_dp_time_ask(&game, frame, most);
  LEAVE_VOID();
#else
  (void)frame;
  (void)most;
#endif
}

const uint32_t *kit_module_time_trace(uint32_t *words) {
#ifdef MODULE_dp_time_trace
  ENTER(NULL)
  uint32_t at = MODULE_dp_time_trace(&game), count;
  const uint8_t *head = at ? kit_module_memory(at, 4) : NULL;
  if (!head) {
    WASM_CALL_END();
    return NULL;
  }
  memcpy(&count, head, 4);
  const uint8_t *body = kit_module_memory(at + 4, count * 4u);
  if (!body) {
    WASM_CALL_END();
    return NULL;
  }
  *words = count;
  LEAVE_VAL(const uint32_t *, (const uint32_t *)body);
#else
  (void)words;
  return NULL;
#endif
}

void dp_extra_set(uint32_t index, int32_t enabled) {
#ifdef MODULE_dp_extra_set
  ENTER()
  MODULE_dp_extra_set(&game, index, enabled);
  LEAVE_VOID();
#else
  (void)index;
  (void)enabled;
#endif
}

int dp_has_extra_set(void) {
#ifdef MODULE_dp_extra_set
  return 1;
#else
  return 0;
#endif
}

int dp_view_set(int width, int height) {
#ifdef MODULE_dp_view_set
  ENTER(0)
  LEAVE_VAL(int, MODULE_dp_view_set(&game, width, height) != 0);
#else
  (void)width;
  (void)height;
  return 0;
#endif
}

// whether the game is paused partway through its frame, by the function the module says it with, dp_paused unless the
// build was told another (MODULE_PAUSED); a module with none never pauses
int kit_frame_paused(void) {
#ifdef MODULE_PAUSED
  ENTER(0)
  LEAVE_VAL(int, MODULE_PAUSED(&game) != 0);
#else
  return 0;
#endif
}
