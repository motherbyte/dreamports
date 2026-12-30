/*
 * Remappable per-console keyboard and controller bindings and atomic TSV
 * persistence for the Dreamports native launcher. Zero SDL3 headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "controls.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

typedef struct key_meta {
  dp_key_code code;
  const char *id;
  const char *label;
} key_meta;

static const key_meta KEY_TABLE[DP_KEY_COUNT] = {
  { DP_KEY_NONE, "NONE", "None" },
  { DP_KEY_A, "A", "A" }, { DP_KEY_B, "B", "B" }, { DP_KEY_C, "C", "C" }, { DP_KEY_D, "D", "D" },
  { DP_KEY_E, "E", "E" }, { DP_KEY_F, "F", "F" }, { DP_KEY_G, "G", "G" }, { DP_KEY_H, "H", "H" },
  { DP_KEY_I, "I", "I" }, { DP_KEY_J, "J", "J" }, { DP_KEY_K, "K", "K" }, { DP_KEY_L, "L", "L" },
  { DP_KEY_M, "M", "M" }, { DP_KEY_N, "N", "N" }, { DP_KEY_O, "O", "O" }, { DP_KEY_P, "P", "P" },
  { DP_KEY_Q, "Q", "Q" }, { DP_KEY_R, "R", "R" }, { DP_KEY_S, "S", "S" }, { DP_KEY_T, "T", "T" },
  { DP_KEY_U, "U", "U" }, { DP_KEY_V, "V", "V" }, { DP_KEY_W, "W", "W" }, { DP_KEY_X, "X", "X" },
  { DP_KEY_Y, "Y", "Y" }, { DP_KEY_Z, "Z", "Z" },
  { DP_KEY_0, "0", "0" }, { DP_KEY_1, "1", "1" }, { DP_KEY_2, "2", "2" }, { DP_KEY_3, "3", "3" },
  { DP_KEY_4, "4", "4" }, { DP_KEY_5, "5", "5" }, { DP_KEY_6, "6", "6" }, { DP_KEY_7, "7", "7" },
  { DP_KEY_8, "8", "8" }, { DP_KEY_9, "9", "9" },
  { DP_KEY_UP, "UP", "Arrow Up" }, { DP_KEY_DOWN, "DOWN", "Arrow Down" },
  { DP_KEY_LEFT, "LEFT", "Arrow Left" }, { DP_KEY_RIGHT, "RIGHT", "Arrow Right" },
  { DP_KEY_ENTER, "ENTER", "Enter" }, { DP_KEY_BACKSPACE, "BACKSPACE", "Backspace" },
  { DP_KEY_SPACE, "SPACE", "Space" }, { DP_KEY_TAB, "TAB", "Tab" }, { DP_KEY_ESCAPE, "ESCAPE", "Esc" },
  { DP_KEY_LSHIFT, "LSHIFT", "Left Shift" }, { DP_KEY_RSHIFT, "RSHIFT", "Right Shift" },
  { DP_KEY_LCTRL, "LCTRL", "Left Ctrl" }, { DP_KEY_RCTRL, "RCTRL", "Right Ctrl" },
  { DP_KEY_LALT, "LALT", "Left Alt" }, { DP_KEY_RALT, "RALT", "Right Alt" },
  { DP_KEY_MINUS, "MINUS", "-" }, { DP_KEY_EQUALS, "EQUALS", "=" },
  { DP_KEY_LBRACKET, "LBRACKET", "[" }, { DP_KEY_RBRACKET, "RBRACKET", "]" },
  { DP_KEY_SEMICOLON, "SEMICOLON", ";" }, { DP_KEY_APOSTROPHE, "APOSTROPHE", "'" },
  { DP_KEY_COMMA, "COMMA", "," }, { DP_KEY_PERIOD, "PERIOD", "." },
  { DP_KEY_SLASH, "SLASH", "/" }, { DP_KEY_BACKSLASH, "BACKSLASH", "\\" },
  { DP_KEY_GRAVE, "GRAVE", "`" },
  { DP_KEY_F1, "F1", "F1" }, { DP_KEY_F2, "F2", "F2" }, { DP_KEY_F3, "F3", "F3" },
  { DP_KEY_F4, "F4", "F4" }, { DP_KEY_F5, "F5", "F5" }, { DP_KEY_F6, "F6", "F6" },
  { DP_KEY_F7, "F7", "F7" }, { DP_KEY_F8, "F8", "F8" }, { DP_KEY_F9, "F9", "F9" },
  { DP_KEY_F10, "F10", "F10" }, { DP_KEY_F11, "F11", "F11" }, { DP_KEY_F12, "F12", "F12" },
  { DP_KEY_KP_0, "KP_0", "Num 0" }, { DP_KEY_KP_1, "KP_1", "Num 1" }, { DP_KEY_KP_2, "KP_2", "Num 2" },
  { DP_KEY_KP_3, "KP_3", "Num 3" }, { DP_KEY_KP_4, "KP_4", "Num 4" }, { DP_KEY_KP_5, "KP_5", "Num 5" },
  { DP_KEY_KP_6, "KP_6", "Num 6" }, { DP_KEY_KP_7, "KP_7", "Num 7" }, { DP_KEY_KP_8, "KP_8", "Num 8" },
  { DP_KEY_KP_9, "KP_9", "Num 9" }, { DP_KEY_KP_ENTER, "KP_ENTER", "Num Enter" }
};

typedef struct pad_meta {
  dp_pad_code code;
  const char *id;
  const char *label;
} pad_meta;

static const pad_meta PAD_TABLE[DP_PAD_COUNT] = {
  { DP_PAD_NONE, "NONE", "None" },
  { DP_PAD_A, "A", "A" }, { DP_PAD_B, "B", "B" }, { DP_PAD_X, "X", "X" }, { DP_PAD_Y, "Y", "Y" },
  { DP_PAD_LB, "LB", "LB" }, { DP_PAD_RB, "RB", "RB" }, { DP_PAD_LT, "LT", "LT" }, { DP_PAD_RT, "RT", "RT" },
  { DP_PAD_BACK, "BACK", "View" }, { DP_PAD_START, "START", "Menu" },
  { DP_PAD_LS, "LS", "LS" }, { DP_PAD_RS, "RS", "RS" },
  { DP_PAD_DPAD_UP, "DPAD_UP", "D-Pad Up" }, { DP_PAD_DPAD_DOWN, "DPAD_DOWN", "D-Pad Down" },
  { DP_PAD_DPAD_LEFT, "DPAD_LEFT", "D-Pad Left" }, { DP_PAD_DPAD_RIGHT, "DPAD_RIGHT", "D-Pad Right" },
  { DP_PAD_LSTICK_UP, "LSTICK_UP", "Left Stick Up" }, { DP_PAD_LSTICK_DOWN, "LSTICK_DOWN", "Left Stick Down" },
  { DP_PAD_LSTICK_LEFT, "LSTICK_LEFT", "Left Stick Left" }, { DP_PAD_LSTICK_RIGHT, "LSTICK_RIGHT", "Left Stick Right" },
  { DP_PAD_RSTICK_UP, "RSTICK_UP", "Right Stick Up" }, { DP_PAD_RSTICK_DOWN, "RSTICK_DOWN", "Right Stick Down" },
  { DP_PAD_RSTICK_LEFT, "RSTICK_LEFT", "Right Stick Left" }, { DP_PAD_RSTICK_RIGHT, "RSTICK_RIGHT", "Right Stick Right" }
};

static int ci_eq(const char *a, const char *b) {
  const unsigned char *pa = (const unsigned char *)(a ? a : "");
  const unsigned char *pb = (const unsigned char *)(b ? b : "");
  while (*pa && *pb) {
    if (tolower(*pa) != tolower(*pb)) return 0;
    pa++;
    pb++;
  }
  return *pa == *pb;
}

const char *dp_key_id(dp_key_code key) {
  if (key < 0 || key >= DP_KEY_COUNT) return "NONE";
  return KEY_TABLE[key].id;
}

const char *dp_key_label(dp_key_code key) {
  if (key < 0 || key >= DP_KEY_COUNT) return "None";
  return KEY_TABLE[key].label;
}

dp_key_code dp_key_from_id(const char *id) {
  if (!id || !id[0]) return DP_KEY_NONE;
  if (ci_eq(id, "ArrowUp")) return DP_KEY_UP;
  if (ci_eq(id, "ArrowDown")) return DP_KEY_DOWN;
  if (ci_eq(id, "ArrowLeft")) return DP_KEY_LEFT;
  if (ci_eq(id, "ArrowRight")) return DP_KEY_RIGHT;
  if (ci_eq(id, "Return")) return DP_KEY_ENTER;
  if (ci_eq(id, "Esc")) return DP_KEY_ESCAPE;
  for (int i = 0; i < DP_KEY_COUNT; i++) {
    if (ci_eq(id, KEY_TABLE[i].id)) return KEY_TABLE[i].code;
  }
  return DP_KEY_NONE;
}

const char *dp_pad_id(dp_pad_code pad) {
  if (pad < 0 || pad >= DP_PAD_COUNT) return "NONE";
  return PAD_TABLE[pad].id;
}

const char *dp_pad_label(dp_pad_code pad) {
  if (pad < 0 || pad >= DP_PAD_COUNT) return "None";
  return PAD_TABLE[pad].label;
}

const char *dp_pad_label_for(dp_pad_code pad, int pad_style) {
  if (pad < 0 || pad >= DP_PAD_COUNT) return "None";
  if (pad_style == 1) {
    switch (pad) {
      case DP_PAD_A: return "Cross";
      case DP_PAD_B: return "Circle";
      case DP_PAD_X: return "Square";
      case DP_PAD_Y: return "Triangle";
      case DP_PAD_LB: return "L1";
      case DP_PAD_RB: return "R1";
      case DP_PAD_LT: return "L2";
      case DP_PAD_RT: return "R2";
      case DP_PAD_BACK: return "Create";
      case DP_PAD_START: return "Options";
      case DP_PAD_LS: return "L3";
      case DP_PAD_RS: return "R3";
      default: break;
    }
  } else if (pad_style == 2) {
    switch (pad) {
      case DP_PAD_A: return "B";
      case DP_PAD_B: return "A";
      case DP_PAD_X: return "Y";
      case DP_PAD_Y: return "X";
      case DP_PAD_LB: return "L";
      case DP_PAD_RB: return "R";
      case DP_PAD_LT: return "ZL";
      case DP_PAD_RT: return "ZR";
      case DP_PAD_BACK: return "-";
      case DP_PAD_START: return "+";
      default: break;
    }
  }
  return PAD_TABLE[pad].label;
}

const char *dp_controls_pad_label_for(dp_pad_code pad, int pad_style) {
  return dp_pad_label_for(pad, pad_style);
}

dp_pad_code dp_pad_from_id(const char *id) {
  if (!id || !id[0]) return DP_PAD_NONE;
  for (int i = 0; i < DP_PAD_COUNT; i++) {
    if (ci_eq(id, PAD_TABLE[i].id)) return PAD_TABLE[i].code;
  }
  return DP_PAD_NONE;
}

void dp_button_label(const char *button_name, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (!button_name || !button_name[0]) return;

  if (strcmp(button_name, "A") == 0 || strcmp(button_name, "B") == 0 ||
      strcmp(button_name, "C") == 0 || strcmp(button_name, "X") == 0 ||
      strcmp(button_name, "Y") == 0 || strcmp(button_name, "Z") == 0 ||
      strcmp(button_name, "L") == 0 || strcmp(button_name, "R") == 0 ||
      strcmp(button_name, "L1") == 0 || strcmp(button_name, "R1") == 0 ||
      strcmp(button_name, "L2") == 0 || strcmp(button_name, "R2") == 0 ||
      strcmp(button_name, "L3") == 0 || strcmp(button_name, "R3") == 0) {
    snprintf(out, out_size, "%s", button_name);
    return;
  }
  if (strcmp(button_name, "C_UP") == 0) { snprintf(out, out_size, "C-Up"); return; }
  if (strcmp(button_name, "C_DOWN") == 0) { snprintf(out, out_size, "C-Down"); return; }
  if (strcmp(button_name, "C_LEFT") == 0) { snprintf(out, out_size, "C-Left"); return; }
  if (strcmp(button_name, "C_RIGHT") == 0) { snprintf(out, out_size, "C-Right"); return; }
  if (strcmp(button_name, "L_ANALOG") == 0) { snprintf(out, out_size, "L Analog"); return; }
  if (strcmp(button_name, "R_ANALOG") == 0) { snprintf(out, out_size, "R Analog"); return; }

  size_t pos = 0u;
  int cap_next = 1;
  for (const unsigned char *p = (const unsigned char *)button_name; *p && pos + 1u < out_size; p++) {
    if (*p == '_') {
      out[pos++] = ' ';
      cap_next = 1;
    } else if (cap_next) {
      out[pos++] = (char)toupper(*p);
      cap_next = 0;
    } else {
      out[pos++] = (char)tolower(*p);
    }
  }
  out[pos] = '\0';
}

/* Console button tables matching kit/consoles.js verbatim. */
static const char *const BTNS_GBA[] = { "A", "B", "L", "R", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_NES[] = { "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_SNES[] = { "A", "B", "X", "Y", "L", "R", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_GB[] = { "A", "B", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_MD[] = { "A", "B", "C", "X", "Y", "Z", "MODE", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_N64[] = { "A", "B", "Z", "L", "R", "START", "C_UP", "C_DOWN", "C_LEFT", "C_RIGHT", "UP", "DOWN", "LEFT", "RIGHT", "STICK_LEFT", "STICK_RIGHT", "STICK_UP", "STICK_DOWN" };
static const char *const BTNS_PS1[] = { "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L1", "R1", "L2", "R2", "L3", "R3", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "STICK_LEFT", "STICK_RIGHT", "STICK_UP", "STICK_DOWN" };
static const char *const BTNS_GC[] = { "A", "B", "X", "Y", "Z", "L", "R", "L_ANALOG", "R_ANALOG", "START", "UP", "DOWN", "LEFT", "RIGHT", "STICK_LEFT", "STICK_RIGHT", "STICK_UP", "STICK_DOWN", "C_UP", "C_DOWN", "C_LEFT", "C_RIGHT" };
static const char *const BTNS_NDS[] = { "A", "B", "X", "Y", "L", "R", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT" };
static const char *const BTNS_PSP[] = { "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L", "R", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "STICK_LEFT", "STICK_RIGHT", "STICK_UP", "STICK_DOWN" };
static const char *const BTNS_MU[] = { "A", "B", "START", "UP", "DOWN", "LEFT", "RIGHT" };

typedef struct console_desc {
  const char *id;
  const char *name;
  const char *const *buttons;
  uint32_t count;
} console_desc;

static const console_desc CONSOLE_DEFS[] = {
  { "gba", "Game Boy Advance", BTNS_GBA, (uint32_t)(sizeof BTNS_GBA / sizeof BTNS_GBA[0]) },
  { "nes", "NES", BTNS_NES, (uint32_t)(sizeof BTNS_NES / sizeof BTNS_NES[0]) },
  { "snes", "Super Nintendo", BTNS_SNES, (uint32_t)(sizeof BTNS_SNES / sizeof BTNS_SNES[0]) },
  { "gb", "Game Boy", BTNS_GB, (uint32_t)(sizeof BTNS_GB / sizeof BTNS_GB[0]) },
  { "gbc", "Game Boy Color", BTNS_GB, (uint32_t)(sizeof BTNS_GB / sizeof BTNS_GB[0]) },
  { "md", "Mega Drive", BTNS_MD, (uint32_t)(sizeof BTNS_MD / sizeof BTNS_MD[0]) },
  { "n64", "Nintendo 64", BTNS_N64, (uint32_t)(sizeof BTNS_N64 / sizeof BTNS_N64[0]) },
  { "ps1", "PlayStation", BTNS_PS1, (uint32_t)(sizeof BTNS_PS1 / sizeof BTNS_PS1[0]) },
  { "ps2", "PlayStation 2", BTNS_PS1, (uint32_t)(sizeof BTNS_PS1 / sizeof BTNS_PS1[0]) },
  { "gamecube", "Nintendo GameCube", BTNS_GC, (uint32_t)(sizeof BTNS_GC / sizeof BTNS_GC[0]) },
  { "nds", "Nintendo DS", BTNS_NDS, (uint32_t)(sizeof BTNS_NDS / sizeof BTNS_NDS[0]) },
  { "psp", "PlayStation Portable", BTNS_PSP, (uint32_t)(sizeof BTNS_PSP / sizeof BTNS_PSP[0]) },
  { "made-up", "Made-up console", BTNS_MU, (uint32_t)(sizeof BTNS_MU / sizeof BTNS_MU[0]) }
};

const char *const *dp_controls_console_buttons(const char *console_id, uint32_t *out_count) {
  if (out_count) *out_count = 0u;
  if (!console_id || !console_id[0]) return NULL;
  for (size_t i = 0u; i < sizeof CONSOLE_DEFS / sizeof CONSOLE_DEFS[0]; i++) {
    if (strcmp(CONSOLE_DEFS[i].id, console_id) == 0) {
      if (out_count) *out_count = CONSOLE_DEFS[i].count;
      return CONSOLE_DEFS[i].buttons;
    }
  }
  return NULL;
}

const char *dp_controls_console_name(const char *console_id) {
  if (!console_id || !console_id[0]) return "Console";
  for (size_t i = 0u; i < sizeof CONSOLE_DEFS / sizeof CONSOLE_DEFS[0]; i++) {
    if (strcmp(CONSOLE_DEFS[i].id, console_id) == 0) return CONSOLE_DEFS[i].name;
  }
  return console_id;
}

uint32_t dp_controls_console_count(void) {
  return (uint32_t)(sizeof CONSOLE_DEFS / sizeof CONSOLE_DEFS[0]);
}

const char *dp_controls_console_id_at(uint32_t index) {
  if (index >= (uint32_t)(sizeof CONSOLE_DEFS / sizeof CONSOLE_DEFS[0])) return NULL;
  return CONSOLE_DEFS[index].id;
}

uint32_t dp_controls_button_bit(const char *console_id, const char *button_name, uint32_t fallback_index) {
  if (!console_id || strcmp(console_id, "gba") != 0 || !button_name) return fallback_index;
  static const struct {
    const char *name;
    uint32_t bit;
  } GBA_BITS[] = {
    { "A", 0u }, { "B", 1u }, { "SELECT", 2u }, { "START", 3u }, { "RIGHT", 4u },
    { "LEFT", 5u }, { "UP", 6u }, { "DOWN", 7u }, { "R", 8u }, { "L", 9u }
  };
  for (size_t i = 0u; i < sizeof GBA_BITS / sizeof GBA_BITS[0]; i++) {
    if (strcmp(GBA_BITS[i].name, button_name) == 0) return GBA_BITS[i].bit;
  }
  return fallback_index;
}

int dp_controls_console_players(const char *console_id) {
  /* the NES kit reads a second controller from bits 8 to 15; no other kit reads one yet */
  return (console_id && strcmp(console_id, "nes") == 0) ? 2 : 1;
}

uint32_t dp_controls_merge_player_buttons(const char *console_id, uint32_t player1_buttons, uint32_t player2_buttons) {
  if (dp_controls_console_players(console_id) <= 1) return player1_buttons;
  return (player1_buttons & 0xFFu) | ((player2_buttons & 0xFFu) << 8);
}

void dp_controls_store_init(dp_controls_store *store) {
  if (!store) return;
  memset(store, 0, sizeof *store);
}

static int norm_port(int port) {
  return (port >= 0 && port < DP_CONTROLS_MAX_PORTS) ? port : 0;
}

static const char *norm_game_id(const char *game_id) {
  if (!game_id || !game_id[0] || strcmp(game_id, "-") == 0) return "";
  return game_id;
}

static void upsert_override_ex(
  dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  const char *button_name,
  int kind,
  const char *value_id
) {
  if (!store || !console_id || !console_id[0] || !button_name || !button_name[0] || !value_id || !value_id[0]) return;
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  for (uint32_t i = 0u; i < store->count; i++) {
    dp_control_override *e = &store->entries[i];
    if (e->kind == kind && e->port == p &&
        strcmp(e->console_id, console_id) == 0 &&
        strcmp(e->game_id, gid) == 0 &&
        strcmp(e->button_name, button_name) == 0) {
      snprintf(e->value_id, sizeof e->value_id, "%s", value_id);
      return;
    }
  }
  if (store->count >= DP_CONTROLS_MAX_OVERRIDES) return;
  dp_control_override *e = &store->entries[store->count++];
  memset(e, 0, sizeof *e);
  snprintf(e->console_id, sizeof e->console_id, "%s", console_id);
  snprintf(e->game_id, sizeof e->game_id, "%s", gid);
  e->port = p;
  snprintf(e->button_name, sizeof e->button_name, "%s", button_name);
  e->kind = kind;
  snprintf(e->value_id, sizeof e->value_id, "%s", value_id);
}

static void remove_override_ex(
  dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  const char *button_name,
  int kind
) {
  if (!store || !console_id || !button_name) return;
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  for (uint32_t i = 0u; i < store->count; i++) {
    const dp_control_override *e = &store->entries[i];
    if (e->kind == kind && e->port == p &&
        strcmp(e->console_id, console_id) == 0 &&
        strcmp(e->game_id, gid) == 0 &&
        strcmp(e->button_name, button_name) == 0) {
      store->entries[i] = store->entries[store->count - 1u];
      store->count--;
      return;
    }
  }
}

static const char *find_override_value_ex(
  const dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  const char *button_name,
  int kind
) {
  if (!store || !console_id || !button_name) return NULL;
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  for (uint32_t i = 0u; i < store->count; i++) {
    const dp_control_override *e = &store->entries[i];
    if (e->kind == kind && e->port == p &&
        strcmp(e->console_id, console_id) == 0 &&
        strcmp(e->game_id, gid) == 0 &&
        strcmp(e->button_name, button_name) == 0) {
      return e->value_id;
    }
  }
  return NULL;
}

static int valid_tsv_token(const char *s) {
  if (!s || !s[0]) return 0;
  for (const char *p = s; *p; p++) {
    if (*p == '\t' || *p == '\r' || *p == '\n') return 0;
  }
  return 1;
}

static int parse_controls_line(dp_controls_store *store, char *line) {
  size_t len = strlen(line);
  while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
  if (len == 0u || line[0] == '#') return 1;

  char *cols[7];
  int ncols = 0;
  char *p = line;
  for (;;) {
    if (ncols >= 7) return 0;
    cols[ncols++] = p;
    char *tab = strchr(p, '\t');
    if (!tab) break;
    *tab = '\0';
    p = tab + 1;
  }
  if (ncols < 4 || ncols > 6) return 0;

  const char *console_id = cols[0];
  const char *button = cols[1];
  const char *kind_str = cols[2];
  const char *val = cols[3];
  const char *game_id = "";
  int port = 0;

  if (!valid_tsv_token(console_id) || !valid_tsv_token(button) || !valid_tsv_token(val)) return 0;

  if (ncols >= 5) {
    if (!valid_tsv_token(cols[4])) return 0;
    game_id = norm_game_id(cols[4]);
  }
  if (ncols == 6) {
    if (cols[5][0] < '0' || cols[5][0] > '3' || cols[5][1] != '\0') return 0;
    port = cols[5][0] - '0';
  }

  int kind = -1;
  if (strcmp(kind_str, "key") == 0) kind = DP_CTRL_KEY;
  else if (strcmp(kind_str, "pad") == 0) kind = DP_CTRL_PAD;
  else return 0;

  upsert_override_ex(store, console_id, game_id, port, button, kind, val);
  return 1;
}

int dp_controls_parse_text(dp_controls_store *store, const char *text, size_t len) {
  if (!store || (!text && len > 0u)) return 0;
  dp_controls_store_init(store);
  if (len == 0u) return 1;
  if (memchr(text, '\0', len) != NULL) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char ch = (unsigned char)text[i];
    if (ch < 0x20u && ch != '\t' && ch != '\n' && ch != '\r') return 0;
  }

  size_t pos = 0u;
  while (pos < len) {
    const char *nl = (const char *)memchr(text + pos, '\n', len - pos);
    size_t line_len = nl ? (size_t)(nl - (text + pos)) : (len - pos);
    if (line_len >= 1024u) return 0;
    char line[1024];
    memcpy(line, text + pos, line_len);
    line[line_len] = '\0';
    if (!parse_controls_line(store, line)) return 0;
    pos = nl ? (pos + line_len + 1u) : len;
  }
  return 1;
}

int dp_controls_load(dp_controls_store *store, const char *path, char *err, size_t err_size) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!store) return 0;
  dp_controls_store_init(store);
  if (!path || !path[0]) return 1;

  FILE *f = fopen(path, "r");
  if (!f) {
    if (errno == ENOENT) return 1;
    if (err && err_size > 0u) snprintf(err, err_size, "Can't read controls file: %s", strerror(errno));
    return 0;
  }

  char line[1024];
  while (fgets(line, sizeof line, f)) {
    (void)parse_controls_line(store, line);
  }
  fclose(f);
  return 1;
}

static int flush_to_disk(FILE *f) {
  if (fflush(f) != 0) return 0;
#ifdef _WIN32
  int fd = _fileno(f);
  if (fd >= 0 && _commit(fd) != 0) return 0;
#else
  int fd = fileno(f);
  if (fd >= 0 && fsync(fd) != 0) return 0;
#endif
  return 1;
}

static int replace_file_atomic(const char *tmp_path, const char *dst_path) {
#ifdef _WIN32
  return MoveFileExA(tmp_path, dst_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 1 : 0;
#else
  return rename(tmp_path, dst_path) == 0 ? 1 : 0;
#endif
}

int dp_controls_save(const dp_controls_store *store, const char *path, char *err, size_t err_size) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!store || !path || !path[0]) {
    if (err && err_size > 0u) snprintf(err, err_size, "Missing controls path.");
    return 0;
  }

  char tmp[4128];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) {
    if (err && err_size > 0u) snprintf(err, err_size, "Controls path too long.");
    return 0;
  }

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    if (err && err_size > 0u) snprintf(err, err_size, "Can't write controls file: %s", strerror(errno));
    return 0;
  }

  fprintf(f, "# dreamports controls v1\n");
  for (uint32_t i = 0u; i < store->count; i++) {
    const dp_control_override *e = &store->entries[i];
    const char *kstr = e->kind == DP_CTRL_KEY ? "key" : "pad";
    if (e->game_id[0] == '\0' && norm_port(e->port) == 0) {
      fprintf(f, "%s\t%s\t%s\t%s\n", e->console_id, e->button_name, kstr, e->value_id);
    } else {
      fprintf(f, "%s\t%s\t%s\t%s\t%s\t%d\n",
              e->console_id, e->button_name, kstr, e->value_id,
              e->game_id[0] ? e->game_id : "-", norm_port(e->port));
    }
  }

  if (ferror(f) || !flush_to_disk(f)) {
    fclose(f);
    remove(tmp);
    if (err && err_size > 0u) snprintf(err, err_size, "Failed flushing controls file.");
    return 0;
  }
  if (fclose(f) != 0 || !replace_file_atomic(tmp, path)) {
    remove(tmp);
    if (err && err_size > 0u) snprintf(err, err_size, "Failed saving controls file.");
    return 0;
  }
  return 1;
}

static const dp_key_code FACE_KEYS[] = {
  DP_KEY_Z, DP_KEY_X, DP_KEY_A, DP_KEY_S,
  DP_KEY_C, DP_KEY_D, DP_KEY_Q, DP_KEY_W,
  DP_KEY_E, DP_KEY_R
};

/* Distinct face/shoulder keys for consoles with STICK_* on W/A/S/D and C_* on I/J/K/L. */
static const dp_key_code STICK_FACE_KEYS[] = {
  DP_KEY_Z, DP_KEY_X, DP_KEY_C, DP_KEY_V,
  DP_KEY_Q, DP_KEY_E, DP_KEY_R, DP_KEY_F,
  DP_KEY_G, DP_KEY_T, DP_KEY_1, DP_KEY_2,
  DP_KEY_3, DP_KEY_4
};

static const dp_pad_code FACE_PADS[] = {
  DP_PAD_A, DP_PAD_B, DP_PAD_X, DP_PAD_Y
};

static const dp_pad_code EXTRA_SHOULDER_PADS[] = {
  DP_PAD_LB, DP_PAD_RB, DP_PAD_RT, DP_PAD_LT, DP_PAD_LS, DP_PAD_RS
};

static uint32_t pad_used_bit(dp_pad_code pad) {
  if (pad <= DP_PAD_NONE || pad >= DP_PAD_COUNT || (int)pad >= 31) return 0u;
  return 1u << (uint32_t)pad;
}

static dp_key_code apply_key_override(dp_key_code base, const char *val) {
  if (!val) return base;
  if (ci_eq(val, "NONE")) return DP_KEY_NONE;
  dp_key_code parsed = dp_key_from_id(val);
  return parsed != DP_KEY_NONE ? parsed : base;
}

static dp_pad_code apply_pad_override(dp_pad_code base, const char *val) {
  if (!val) return base;
  if (ci_eq(val, "NONE")) return DP_PAD_NONE;
  dp_pad_code parsed = dp_pad_from_id(val);
  return parsed != DP_PAD_NONE ? parsed : base;
}

void dp_controls_resolve_ex(
  const dp_controls_store *store,
  const char *console_id,
  const char *console_name,
  const char *const *buttons,
  uint32_t button_count,
  const char *game_id,
  int port,
  dp_console_controls *out
) {
  if (!out) return;
  memset(out, 0, sizeof *out);

  const char *cid = (console_id && console_id[0]) ? console_id : "console";
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  snprintf(out->console_id, sizeof out->console_id, "%s", cid);
  snprintf(
    out->console_name,
    sizeof out->console_name,
    "%s",
    (console_name && console_name[0]) ? console_name : dp_controls_console_name(cid)
  );

  if ((!buttons || button_count == 0u) && console_id && console_id[0]) {
    buttons = dp_controls_console_buttons(console_id, &button_count);
  }
  if (!buttons || button_count == 0u) return;

  uint32_t n = button_count > DP_CONTROLS_MAX_BUTTONS ? DP_CONTROLS_MAX_BUTTONS : button_count;
  out->button_count = n;

  int has_stick = 0;
  int has_gc_triggers = 0;
  int has_n64_z = 0;
  for (uint32_t i = 0u; i < n; i++) {
    const char *name = buttons[i] ? buttons[i] : "";
    if (strncmp(name, "STICK_", 6u) == 0) has_stick = 1;
    if (strcmp(name, "L_ANALOG") == 0 || strcmp(name, "R_ANALOG") == 0) has_gc_triggers = 1;
  }
  if (strcmp(cid, "n64") == 0) has_n64_z = 1;

  const dp_key_code *face_key_pool = has_stick ? STICK_FACE_KEYS : FACE_KEYS;
  size_t num_face_keys = has_stick
    ? (sizeof STICK_FACE_KEYS / sizeof STICK_FACE_KEYS[0])
    : (sizeof FACE_KEYS / sizeof FACE_KEYS[0]);
  size_t face_key = 0u;
  size_t face_pad = 0u;
  size_t num_face_pads = sizeof FACE_PADS / sizeof FACE_PADS[0];
  uint32_t used_pads = 0u;

  for (uint32_t i = 0u; i < n; i++) {
    dp_button_binding *b = &out->buttons[i];
    const char *name = buttons[i] ? buttons[i] : "";
    snprintf(b->name, sizeof b->name, "%s", name);

    dp_key_code dk = DP_KEY_NONE;
    dp_pad_code dp = DP_PAD_NONE;

    if (strcmp(name, "UP") == 0) {
      dk = DP_KEY_UP;
      dp = DP_PAD_DPAD_UP;
    } else if (strcmp(name, "DOWN") == 0) {
      dk = DP_KEY_DOWN;
      dp = DP_PAD_DPAD_DOWN;
    } else if (strcmp(name, "LEFT") == 0) {
      dk = DP_KEY_LEFT;
      dp = DP_PAD_DPAD_LEFT;
    } else if (strcmp(name, "RIGHT") == 0) {
      dk = DP_KEY_RIGHT;
      dp = DP_PAD_DPAD_RIGHT;
    } else if (strcmp(name, "STICK_LEFT") == 0) {
      dk = DP_KEY_A;
      dp = DP_PAD_LSTICK_LEFT;
    } else if (strcmp(name, "STICK_RIGHT") == 0) {
      dk = DP_KEY_D;
      dp = DP_PAD_LSTICK_RIGHT;
    } else if (strcmp(name, "STICK_UP") == 0) {
      dk = DP_KEY_W;
      dp = DP_PAD_LSTICK_UP;
    } else if (strcmp(name, "STICK_DOWN") == 0) {
      dk = DP_KEY_S;
      dp = DP_PAD_LSTICK_DOWN;
    } else if (strcmp(name, "C_UP") == 0) {
      dk = DP_KEY_I;
      dp = DP_PAD_RSTICK_UP;
    } else if (strcmp(name, "C_DOWN") == 0) {
      dk = DP_KEY_K;
      dp = DP_PAD_RSTICK_DOWN;
    } else if (strcmp(name, "C_LEFT") == 0) {
      dk = DP_KEY_J;
      dp = DP_PAD_RSTICK_LEFT;
    } else if (strcmp(name, "C_RIGHT") == 0) {
      dk = DP_KEY_L;
      dp = DP_PAD_RSTICK_RIGHT;
    } else if (strcmp(name, "START") == 0) {
      dk = DP_KEY_ENTER;
      dp = DP_PAD_START;
    } else if (strcmp(name, "SELECT") == 0 || strcmp(name, "MODE") == 0) {
      dk = DP_KEY_BACKSPACE;
      dp = DP_PAD_BACK;
    } else if (strcmp(name, "Z") == 0 && (has_gc_triggers || strcmp(cid, "gamecube") == 0)) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_RB;
    } else if (strcmp(name, "Z") == 0 && has_n64_z) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_LT;
    } else if (strcmp(name, "L") == 0 || strcmp(name, "L1") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = has_gc_triggers ? DP_PAD_LT : DP_PAD_LB;
    } else if (strcmp(name, "R") == 0 || strcmp(name, "R1") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = has_gc_triggers ? DP_PAD_RT : DP_PAD_RB;
    } else if (strcmp(name, "L2") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_LT;
    } else if (strcmp(name, "R2") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_RT;
    } else if (strcmp(name, "L_ANALOG") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_LB;
    } else if (strcmp(name, "R_ANALOG") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_RS;
    } else if (strcmp(name, "L3") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_LS;
    } else if (strcmp(name, "R3") == 0) {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      dp = DP_PAD_RS;
    } else {
      if (face_key < num_face_keys) dk = face_key_pool[face_key++];
      if (face_pad < num_face_pads) {
        dp = FACE_PADS[face_pad++];
      } else {
        for (size_t s = 0u; s < sizeof EXTRA_SHOULDER_PADS / sizeof EXTRA_SHOULDER_PADS[0]; s++) {
          dp_pad_code cand = EXTRA_SHOULDER_PADS[s];
          if ((used_pads & pad_used_bit(cand)) == 0u) {
            dp = cand;
            break;
          }
        }
      }
    }

    if (p > 0) dk = DP_KEY_NONE;
    used_pads |= pad_used_bit(dp);
    b->default_key = dk;
    b->default_pad = dp;
    b->key = dk;
    b->pad = dp;

    if (store) {
      const char *kval = gid[0] ? find_override_value_ex(store, cid, gid, p, name, DP_CTRL_KEY) : NULL;
      if (!kval) kval = find_override_value_ex(store, cid, "", p, name, DP_CTRL_KEY);
      b->key = apply_key_override(b->key, kval);

      const char *pval = gid[0] ? find_override_value_ex(store, cid, gid, p, name, DP_CTRL_PAD) : NULL;
      if (!pval) pval = find_override_value_ex(store, cid, "", p, name, DP_CTRL_PAD);
      b->pad = apply_pad_override(b->pad, pval);
    }
  }
}

void dp_controls_resolve_for_game(
  const dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  dp_console_controls *out
) {
  dp_controls_resolve_ex(store, console_id, NULL, NULL, 0u, game_id, port, out);
}

void dp_controls_resolve(
  const dp_controls_store *store,
  const char *console_id,
  const char *console_name,
  const char *const *buttons,
  uint32_t button_count,
  dp_console_controls *out
) {
  dp_controls_resolve_ex(store, console_id, console_name, buttons, button_count, NULL, 0, out);
}

static void sync_button_store_ex(
  dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  const dp_button_binding *b
) {
  if (!store || !console_id || !b) return;
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);

  dp_key_code base_key = b->default_key;
  dp_pad_code base_pad = b->default_pad;
  if (gid[0]) {
    base_key = apply_key_override(base_key, find_override_value_ex(store, console_id, "", p, b->name, DP_CTRL_KEY));
    base_pad = apply_pad_override(base_pad, find_override_value_ex(store, console_id, "", p, b->name, DP_CTRL_PAD));
  }

  if (b->key == base_key) remove_override_ex(store, console_id, gid, p, b->name, DP_CTRL_KEY);
  else upsert_override_ex(store, console_id, gid, p, b->name, DP_CTRL_KEY, dp_key_id(b->key));

  if (b->pad == base_pad) remove_override_ex(store, console_id, gid, p, b->name, DP_CTRL_PAD);
  else upsert_override_ex(store, console_id, gid, p, b->name, DP_CTRL_PAD, dp_pad_id(b->pad));
}

int dp_controls_rebind_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_key_code new_key,
  char *note,
  size_t note_size
) {
  if (note && note_size > 0u) note[0] = '\0';
  if (!cc || button_index >= cc->button_count) return 0;
  if (new_key < 0 || new_key >= DP_KEY_COUNT) return 0;

  if (new_key == DP_KEY_ESCAPE) {
    if (note && note_size > 0u) {
      snprintf(note, note_size, "Esc is reserved for returning to the launcher.");
    }
    return 0;
  }

  dp_button_binding *target = &cc->buttons[button_index];
  dp_key_code old_key = target->key;
  char blabel[64];
  dp_button_label(target->name, blabel, sizeof blabel);

  int swapped_idx = -1;
  if (new_key != DP_KEY_NONE && new_key != old_key) {
    for (uint32_t i = 0u; i < cc->button_count; i++) {
      if (i == button_index) continue;
      if (cc->buttons[i].key == new_key) {
        cc->buttons[i].key = old_key;
        swapped_idx = (int)i;
        sync_button_store_ex(store, cc->console_id, game_id, port, &cc->buttons[i]);
        break;
      }
    }
  }

  target->key = new_key;
  sync_button_store_ex(store, cc->console_id, game_id, port, target);

  if (note && note_size > 0u) {
    if (new_key == DP_KEY_NONE) {
      snprintf(note, note_size, "%s key unbound.", blabel);
    } else if (swapped_idx >= 0) {
      char olabel[64];
      dp_button_label(cc->buttons[swapped_idx].name, olabel, sizeof olabel);
      if (old_key == DP_KEY_NONE) {
        snprintf(note, note_size, "%s set to %s (%s unbound).", blabel, dp_key_label(new_key), olabel);
      } else {
        snprintf(note, note_size, "%s set to %s (swapped with %s).", blabel, dp_key_label(new_key), olabel);
      }
    } else {
      snprintf(note, note_size, "%s key set to %s.", blabel, dp_key_label(new_key));
    }
  }
  return 1;
}

int dp_controls_rebind_key(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_key_code new_key,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_key_for_game(store, cc, NULL, 0, button_index, new_key, note, note_size);
}

int dp_controls_rebind_pad_styled_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_pad_code new_pad,
  int pad_style,
  char *note,
  size_t note_size
) {
  if (note && note_size > 0u) note[0] = '\0';
  if (!cc || button_index >= cc->button_count) return 0;
  if (new_pad < 0 || new_pad >= DP_PAD_COUNT) return 0;

  dp_button_binding *target = &cc->buttons[button_index];
  dp_pad_code old_pad = target->pad;
  char blabel[64];
  dp_button_label(target->name, blabel, sizeof blabel);

  int swapped_idx = -1;
  if (new_pad != DP_PAD_NONE && new_pad != old_pad) {
    for (uint32_t i = 0u; i < cc->button_count; i++) {
      if (i == button_index) continue;
      if (cc->buttons[i].pad == new_pad) {
        cc->buttons[i].pad = old_pad;
        swapped_idx = (int)i;
        sync_button_store_ex(store, cc->console_id, game_id, port, &cc->buttons[i]);
        break;
      }
    }
  }

  target->pad = new_pad;
  sync_button_store_ex(store, cc->console_id, game_id, port, target);

  if (note && note_size > 0u) {
    if (new_pad == DP_PAD_NONE) {
      snprintf(note, note_size, "%s controller unbound.", blabel);
    } else {
      const char *plabel = dp_pad_label_for(new_pad, pad_style);
      if (swapped_idx >= 0) {
        char olabel[64];
        dp_button_label(cc->buttons[swapped_idx].name, olabel, sizeof olabel);
        if (old_pad == DP_PAD_NONE) {
          snprintf(note, note_size, "%s set to %s (%s unbound).", blabel, plabel, olabel);
        } else {
          snprintf(note, note_size, "%s set to %s (swapped with %s).", blabel, plabel, olabel);
        }
      } else {
        snprintf(note, note_size, "%s controller set to %s.", blabel, plabel);
      }
    }
  }
  return 1;
}

int dp_controls_rebind_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_pad_code new_pad,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_pad_styled_for_game(store, cc, game_id, port, button_index, new_pad, 0, note, note_size);
}

int dp_controls_rebind_pad_styled(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_pad_code new_pad,
  int pad_style,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_pad_styled_for_game(store, cc, NULL, 0, button_index, new_pad, pad_style, note, note_size);
}

int dp_controls_rebind_pad(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_pad_code new_pad,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_pad_styled_for_game(store, cc, NULL, 0, button_index, new_pad, 0, note, note_size);
}

int dp_controls_unbind_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_key_for_game(store, cc, game_id, port, button_index, DP_KEY_NONE, note, note_size);
}

int dp_controls_unbind_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_pad_styled_for_game(store, cc, game_id, port, button_index, DP_PAD_NONE, 0, note, note_size);
}

int dp_controls_unbind_key(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_key_for_game(store, cc, NULL, 0, button_index, DP_KEY_NONE, note, note_size);
}

int dp_controls_unbind_pad(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  char *note,
  size_t note_size
) {
  return dp_controls_rebind_pad_styled_for_game(store, cc, NULL, 0, button_index, DP_PAD_NONE, 0, note, note_size);
}

void dp_controls_reset_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index
) {
  if (!cc || button_index >= cc->button_count) return;
  dp_button_binding *b = &cc->buttons[button_index];
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  dp_key_code base_key = b->default_key;
  if (gid[0] && store) {
    base_key = apply_key_override(base_key, find_override_value_ex(store, cc->console_id, "", p, b->name, DP_CTRL_KEY));
  }
  b->key = base_key;
  sync_button_store_ex(store, cc->console_id, gid, p, b);
}

void dp_controls_reset_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index
) {
  if (!cc || button_index >= cc->button_count) return;
  dp_button_binding *b = &cc->buttons[button_index];
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  dp_pad_code base_pad = b->default_pad;
  if (gid[0] && store) {
    base_pad = apply_pad_override(base_pad, find_override_value_ex(store, cc->console_id, "", p, b->name, DP_CTRL_PAD));
  }
  b->pad = base_pad;
  sync_button_store_ex(store, cc->console_id, gid, p, b);
}

void dp_controls_reset_key(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index) {
  dp_controls_reset_key_for_game(store, cc, NULL, 0, button_index);
}

void dp_controls_reset_pad(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index) {
  dp_controls_reset_pad_for_game(store, cc, NULL, 0, button_index);
}

void dp_controls_reset_button(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index) {
  if (!cc || button_index >= cc->button_count) return;
  dp_button_binding *b = &cc->buttons[button_index];
  b->key = b->default_key;
  b->pad = b->default_pad;
  sync_button_store_ex(store, cc->console_id, NULL, 0, b);
}

void dp_controls_reset_game(
  dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  dp_console_controls *cc
) {
  const char *cid = (console_id && console_id[0]) ? console_id : (cc ? cc->console_id : NULL);
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  if (store && cid && cid[0]) {
    uint32_t write = 0u;
    for (uint32_t i = 0u; i < store->count; i++) {
      const dp_control_override *e = &store->entries[i];
      if (strcmp(e->console_id, cid) == 0 && strcmp(e->game_id, gid) == 0 && e->port == p) continue;
      store->entries[write++] = store->entries[i];
    }
    store->count = write;
  }
  if (cc && cid && cid[0]) {
    char saved_cid[64], saved_cname[128];
    char btn_names[DP_CONTROLS_MAX_BUTTONS][64];
    const char *btn_ptrs[DP_CONTROLS_MAX_BUTTONS];
    uint32_t cnt = cc->button_count > DP_CONTROLS_MAX_BUTTONS ? DP_CONTROLS_MAX_BUTTONS : cc->button_count;
    snprintf(saved_cid, sizeof saved_cid, "%s", cid);
    snprintf(saved_cname, sizeof saved_cname, "%s", cc->console_name);
    for (uint32_t i = 0u; i < cnt; i++) {
      snprintf(btn_names[i], sizeof btn_names[i], "%s", cc->buttons[i].name);
      btn_ptrs[i] = btn_names[i];
    }
    dp_controls_resolve_ex(store, saved_cid, saved_cname[0] ? saved_cname : NULL,
                           cnt > 0u ? btn_ptrs : NULL, cnt, gid, p, cc);
  }
}

int dp_controls_has_game_overrides(
  const dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port
) {
  if (!store || !console_id || !console_id[0]) return 0;
  const char *gid = norm_game_id(game_id);
  int p = norm_port(port);
  for (uint32_t i = 0u; i < store->count; i++) {
    const dp_control_override *e = &store->entries[i];
    if (strcmp(e->console_id, console_id) == 0 && strcmp(e->game_id, gid) == 0 && e->port == p) {
      return 1;
    }
  }
  return 0;
}

void dp_controls_reset_console(dp_controls_store *store, dp_console_controls *cc) {
  if (!cc) return;
  if (store) {
    uint32_t write = 0u;
    for (uint32_t i = 0u; i < store->count; i++) {
      if (strcmp(store->entries[i].console_id, cc->console_id) != 0 ||
          store->entries[i].game_id[0] != '\0' || store->entries[i].port != 0) {
        store->entries[write++] = store->entries[i];
      }
    }
    store->count = write;
  }
  for (uint32_t i = 0u; i < cc->button_count; i++) {
    cc->buttons[i].key = cc->buttons[i].default_key;
    cc->buttons[i].pad = cc->buttons[i].default_pad;
  }
}

void dp_controls_reset_all(dp_controls_store *store) {
  if (!store) return;
  store->count = 0u;
}

#define DP_PAD_REP_TIME_MASK 0x00FFFFFFFFFFFFFFULL

uint32_t dp_pad_repeat_step(uint32_t cur_dir, uint64_t now_ms, uint32_t *held_dir, uint64_t *next_ms) {
  if (!held_dir || !next_ms) return 0u;
  if (cur_dir != *held_dir) {
    *held_dir = cur_dir;
    *next_ms = (now_ms + (uint64_t)DP_PAD_REPEAT_DELAY_MS) & DP_PAD_REP_TIME_MASK;
    return cur_dir;
  }
  if (cur_dir != 0u) {
    uint64_t target_ms = *next_ms & DP_PAD_REP_TIME_MASK;
    uint32_t count = (uint32_t)(*next_ms >> 56);
    if (now_ms >= target_ms) {
      if (count < 255u) count++;
      uint64_t step = (count >= DP_PAD_REPEAT_ACCEL_COUNT)
        ? (uint64_t)DP_PAD_REPEAT_FAST_MS
        : (uint64_t)DP_PAD_REPEAT_STEP_MS;
      *next_ms = (((uint64_t)count) << 56) | ((now_ms + step) & DP_PAD_REP_TIME_MASK);
      return cur_dir;
    }
  }
  return 0u;
}

int dp_rumble_decide(
  uint8_t was_small,
  uint8_t was_large,
  uint8_t small,
  uint8_t large,
  uint64_t since_ms,
  uint16_t *out_low_frequency,
  uint16_t *out_high_frequency,
  uint32_t *out_duration_ms
) {
  if (out_low_frequency) *out_low_frequency = 0u;
  if (out_high_frequency) *out_high_frequency = 0u;
  if (out_duration_ms) *out_duration_ms = 0u;
  int was_on = was_small != 0u || was_large != 0u;
  int now_on = small != 0u || large != 0u;
  if (!was_on && !now_on) return 0;
  int changed = was_small != small || was_large != large;
  if (!changed && now_on && since_ms < (uint64_t)DP_RUMBLE_REFRESH_MS) return 0;
  if (!now_on) return 1;
  if (out_low_frequency) *out_low_frequency = (uint16_t)((uint32_t)large * 257u);
  if (out_high_frequency) *out_high_frequency = small ? 0xFFFFu : 0u;
  if (out_duration_ms) *out_duration_ms = DP_RUMBLE_DURATION_MS;
  return 1;
}
