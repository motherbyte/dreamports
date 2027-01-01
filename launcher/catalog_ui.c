/*
 * Native-resolution Game Catalog screen matching dreamports.net
 * (drifting pixel-art labels background, 3-column 56px carousel top bar,
 * two-level Systems -> Games stage row, radial game glow, 2px notched frames,
 * Monocraft typography, WebP stills, corner cursor brackets, auto-width
 * nameplate, and quiet bottom corner buttons). Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "catalog_ui.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILTER_CONSOLES 16
#define INS_MAX_LINES 16
#define INS_MAX_ACH_SLOTS 8
#define INS_SCROLL_THUMB_MS 900u

static int ins_wrap(dp_font_style style, const char *text, double max_w, int start[INS_MAX_LINES], int len[INS_MAX_LINES]);
static int ins_stop_count(const dp_catalog_ui *ui, const dp_catalog_game *g);

typedef struct console_entry {
  char id[24];
  char name[64];
  int count;
  int first_game_idx;
} console_entry;

typedef struct catalog_layout {
  int w, h;
  int top_h, bot_h;
  int card_w, card_h, bz, rise, cg, ca, card_step;
  int row_y, center_x;
  double d1, dn; /* how far the first neighbour's centre is from the middle, and each one after it */

  int shoulders; /* whether L and R show beside the tabs */
  int btn_l_x, btn_l_y, btn_l_w, btn_l_h;
  int btn_r_x, btn_r_y, btn_r_w, btn_r_h;
  int tab0_x, tab0_y, tab0_w, tab0_h;
  int tab1_x, tab1_y, tab1_w, tab1_h;
  int tabs_x, tabs_y, tabs_w, tabs_h, tabs_step, tabs_fade;
  double tabs_ch;
  int tabs_small; /* 560 wide or less: the tabs' words at 12px, 5px each side (.tabs and .tab on a narrow screen) */

  int search_x, search_y, search_w, search_h;
  int search_end_x, search_end_y, search_end_w, search_end_h;
  int btn_sound_x, btn_sound_y, btn_sound_w, btn_sound_h;
  int sound_key, pad_x, pad_w; /* whether the sound's key is drawn, and the controller's icon, 0 wide when not */

  int np_x, np_y, np_w, np_h;
  int np_key_w, np_text_x, np_text_y, np_text_w, np_l1_lines;
  int corner_y, corner_h;
  int corners_icon_only;
  int btn_back_x, btn_back_w, show_back;
  int btn_set_x, btn_set_w;
  int btn_about_x, btn_about_w;
  int btn_prof_x, btn_prof_w;
  int btn_get_x, btn_get_w;
  int btn_find_x, btn_find_w;

  /* Optional search-bar OSK toggle button (24x24) */
  int osk_btn_x, osk_btn_y, osk_btn_w, osk_btn_h;

  /* Dreamports Shelf/View Strip */
  int shelf_show;
  int shelf_y, shelf_h;
  int shelf_seg_x, shelf_seg_w;
  int shelf_seg_count;
  dp_catalog_shelf shelf_ids[4];
  char shelf_labels[4][28];
  int shelf_seg_widths[4];
  int shelf_compact_font;
  int shelf_has_right;
  int btn_sort_x, btn_sort_w;
  char sort_label[28];
  int btn_view_x, btn_view_w;
  int view_icon_only;
  int shelf_total_stops;
} catalog_layout;

static int point_in_box(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

/* Fold a UTF-8 byte sequence at `s` into lowercase for ASCII and Latin-1 Supplement (0xC3 0x80..0x9E). */
static uint32_t utf8_fold_next(const unsigned char **p) {
  const unsigned char *s = *p;
  unsigned char c = s[0];
  if (c < 0x80u) {
    *p = s + 1;
    return (uint32_t)tolower(c);
  }
  if (c == 0xC3u && (s[1] & 0xC0u) == 0x80u) {
    unsigned char b = s[1];
    *p = s + 2;
    if (b >= 0x80u && b <= 0x9Eu && b != 0x97u) b = (unsigned char)(b + 0x20u);
    return 0xC300u | (uint32_t)b;
  }
  if ((c & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
    *p = s + 2;
    return ((uint32_t)c << 8) | (uint32_t)s[1];
  }
  if ((c & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
    *p = s + 3;
    return ((uint32_t)c << 16) | ((uint32_t)s[1] << 8) | (uint32_t)s[2];
  }
  if ((c & 0xF8u) == 0xF0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u && (s[3] & 0xC0u) == 0x80u) {
    *p = s + 4;
    return ((uint32_t)c << 24) | ((uint32_t)s[1] << 16) | ((uint32_t)s[2] << 8) | (uint32_t)s[3];
  }
  *p = s + 1;
  return (uint32_t)c;
}

static int ci_eq_s(const char *a, const char *b) {
  const unsigned char *pa = (const unsigned char *)(a ? a : "");
  const unsigned char *pb = (const unsigned char *)(b ? b : "");
  while (*pa && *pb) {
    if (tolower(*pa) != tolower(*pb)) return 0;
    pa++;
    pb++;
  }
  return *pa == '\0' && *pb == '\0';
}

static int ci_cmp_s(const char *a, const char *b) {
  const unsigned char *pa = (const unsigned char *)(a ? a : "");
  const unsigned char *pb = (const unsigned char *)(b ? b : "");
  while (*pa && *pb) {
    int ca = tolower(*pa);
    int cb = tolower(*pb);
    if (ca != cb) return ca - cb;
    pa++;
    pb++;
  }
  return (int)*pa - (int)*pb;
}

static int ci_contains(const char *haystack, const char *needle) {
  if (!needle || !needle[0]) return 1;
  if (!haystack || !haystack[0]) return 0;
  const unsigned char *h = (const unsigned char *)haystack;
  while (*h) {
    const unsigned char *hp = h;
    const unsigned char *np = (const unsigned char *)needle;
    int ok = 1;
    while (*np) {
      if (!*hp) {
        ok = 0;
        break;
      }
      if (utf8_fold_next(&hp) != utf8_fold_next(&np)) {
        ok = 0;
        break;
      }
    }
    if (ok) return 1;
    (void)utf8_fold_next(&h);
  }
  return 0;
}

static const char *canonical_console_name(const char *id, const char *fallback) {
  if (id && id[0]) {
    if (ci_eq_s(id, "nes")) return "NES";
    if (ci_eq_s(id, "snes")) return "Super NES";
    if (ci_eq_s(id, "gb")) return "Game Boy";
    if (ci_eq_s(id, "gbc")) return "Game Boy Color";
    if (ci_eq_s(id, "gba")) return "Game Boy Advance";
    if (ci_eq_s(id, "nds")) return "Nintendo DS";
    if (ci_eq_s(id, "md")) return "Mega Drive";
    if (ci_eq_s(id, "n64")) return "Nintendo 64";
    if (ci_eq_s(id, "gamecube")) return "GameCube";
    if (ci_eq_s(id, "ps1")) return "PlayStation";
    if (ci_eq_s(id, "ps2")) return "PlayStation 2";
    if (ci_eq_s(id, "psp")) return "PSP";
  }
  if (fallback && fallback[0]) return fallback;
  return (id && id[0]) ? id : "Console";
}

/* Whether a game has a place in the row shown: in Make, every Dreamport being made, and in Dreamports, all of them but
 * the early ones, until Settings show those. One the launcher was opened at the page of has its place too. */
static int game_in_row(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  if (ui->tab_idx == 1) return g->is_making;
  return !g->is_early || ui->early_dreamports || (ui->open_id[0] && strcmp(ui->open_id, g->game_id) == 0);
}

/* whether the row leaves Dreamports out (leftOut) */
static int row_leaves_out(const dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!cat || ui->tab_idx != 0) return 0;
  for (uint32_t i = 0u; i < cat->count; i++) {
    if (!game_in_row(ui, &cat->games[i])) return 1;
  }
  return 0;
}

/* What an empty row says, and a second line under it, as the site's does (settleRow). */
static const char *empty_row_note(const dp_catalog_ui *ui, const dp_catalog *cat, const char **help) {
  if (help) *help = "";
  if (ui && ui->async_loading && (!cat || cat->count == 0u)) {
    if (help) *help = "Scanning your installed Dreamports.";
    return "Loading Dreamports...";
  }
  if (!cat || cat->count == 0u) return "Get Dreamports";
  if (ui->search_query[0]) {
    if (help) {
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        int style = dp_ui_get_pad_style();
        if (style == DP_UI_PAD_STYLE_PS) *help = "Circle to clear search";
        else if (style == DP_UI_PAD_STYLE_NINTENDO) *help = "A to clear search";
        else *help = "B to clear search";
      } else if (ui->input_mode == DP_UI_INPUT_TOUCH) {
        *help = "Tap X to clear search";
      } else {
        *help = "Esc to clear search";
      }
    }
    return "Nothing matches";
  }
  if (ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_FAVORITES) {
    if (help) {
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        int style = dp_ui_get_pad_style();
        if (style == DP_UI_PAD_STYLE_PS) *help = "Open a game or press Square to pin it here";
        else if (style == DP_UI_PAD_STYLE_NINTENDO) *help = "Open a game or press Y to pin it here";
        else *help = "Open a game or press X to pin it here";
      } else if (ui->input_mode == DP_UI_INPUT_TOUCH) {
        *help = "Open any game and tap the star to pin it here";
      } else {
        *help = "Press F on any game to pin it here";
      }
    }
    return "No favorites yet";
  }
  if (row_leaves_out(ui, cat)) {
    if (help) *help = "Settings can show the early ones.";
    return "No Dreamport is far enough along yet";
  }
  return "Nothing here yet";
}

static const dp_catalog_game_meta *find_game_meta(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  if (!ui || !g || !ui->game_meta || ui->game_meta_count <= 0 || !g->game_id[0]) return NULL;
  for (int i = 0; i < ui->game_meta_count; i++) {
    const dp_catalog_game_meta *m = &ui->game_meta[i];
    if (m->game_id[0] && strncmp(m->game_id, g->game_id, sizeof m->game_id - 1u) == 0 &&
        g->game_id[strlen(m->game_id)] == '\0') {
      return m;
    }
  }
  return NULL;
}

static dp_catalog_game_meta *ensure_game_meta_mut(dp_catalog_ui *ui, const dp_catalog_game *g) {
  if (!ui || !g || !g->game_id[0]) return NULL;
  for (int i = 0; i < ui->game_meta_count; i++) {
    dp_catalog_game_meta *m = &ui->game_meta[i];
    if (m->game_id[0] && strncmp(m->game_id, g->game_id, sizeof m->game_id - 1u) == 0 &&
        g->game_id[strlen(m->game_id)] == '\0') {
      return m;
    }
  }
  if (ui->game_meta_count >= ui->game_meta_cap) {
    int ncap = ui->game_meta_cap > 0 ? ui->game_meta_cap * 2 : 16;
    dp_catalog_game_meta *nb = (dp_catalog_game_meta *)realloc(ui->game_meta, (size_t)ncap * sizeof(*nb));
    if (!nb) return NULL;
    ui->game_meta = nb;
    ui->game_meta_cap = ncap;
  }
  dp_catalog_game_meta *m = &ui->game_meta[ui->game_meta_count++];
  memset(m, 0, sizeof *m);
  snprintf(m->game_id, sizeof m->game_id, "%.63s", g->game_id);
  return m;
}

static void catalog_count_meta(const dp_catalog_ui *ui, const dp_catalog *cat, int *out_recent, int *out_favs) {
  int rec = 0, fav = 0;
  if (ui && cat) {
    for (uint32_t i = 0u; i < cat->count; i++) {
      const dp_catalog_game *g = &cat->games[i];
      if (g->is_early && !ui->early_dreamports) continue;
      const dp_catalog_game_meta *m = find_game_meta(ui, g);
      if (!m) continue;
      if (m->last_played_ms > 0u) rec++;
      if (m->favorite) fav++;
    }
  }
  if (out_recent) *out_recent = rec;
  if (out_favs) *out_favs = fav;
}

static void format_play_duration(uint64_t sec, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (sec == 0u) return;
  if (sec < 60u) {
    snprintf(out, out_sz, "<1m");
    return;
  }
  uint64_t mins = sec / 60u;
  if (mins < 60u) {
    snprintf(out, out_sz, "%llum", (unsigned long long)mins);
    return;
  }
  uint64_t hrs = mins / 60u;
  uint64_t rem = mins % 60u;
  if (rem > 0u) snprintf(out, out_sz, "%lluh %llum", (unsigned long long)hrs, (unsigned long long)rem);
  else snprintf(out, out_sz, "%lluh", (unsigned long long)hrs);
}

static void format_relative_played(uint64_t now_ms, uint64_t last_ms, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (last_ms == 0u) return;
  const uint64_t day_ms = 86400000ULL;
  if (now_ms > 0u) {
    uint64_t diff = (now_ms > last_ms) ? (now_ms - last_ms) : 0u;
    uint64_t days = diff / day_ms;
    if (days == 0u) {
      snprintf(out, out_sz, "Today");
      return;
    }
    if (days == 1u) {
      snprintf(out, out_sz, "Yesterday");
      return;
    }
    if (days <= 6u) {
      snprintf(out, out_sz, "%llud ago", (unsigned long long)days);
      return;
    }
  }
  char full[40];
  dp_ui_format_date_ms((int64_t)last_ms, full, sizeof full);
  if (!full[0]) return;
  /* Trim trailing " YYYY" to keep compact "6 Dec" format matching design spec */
  char *sp1 = strchr(full, ' ');
  char *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL;
  if (sp2) *sp2 = '\0';
  snprintf(out, out_sz, "%.*s", (int)(out_sz - 1u), full);
}

static dp_catalog_sort effective_sort_mode(const dp_catalog_ui *ui) {
  if (!ui) return DP_CATALOG_SORT_ALPHA;
  if (ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_CONTINUE && !ui->sort_user_picked) {
    return DP_CATALOG_SORT_RECENT;
  }
  return ui->sort_mode;
}

static void sync_shelf_defaults(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui) return;
  int rec = 0, fav = 0;
  catalog_count_meta(ui, cat, &rec, &fav);
  (void)fav;
  if (rec > 0 && !ui->shelf_user_picked && ui->shelf == DP_CATALOG_SHELF_SYSTEMS &&
      !ui->in_system_view && !ui->filter_console[0]) {
    ui->shelf = DP_CATALOG_SHELF_CONTINUE;
  } else if (rec == 0 && ui->shelf == DP_CATALOG_SHELF_CONTINUE) {
    ui->shelf = DP_CATALOG_SHELF_SYSTEMS;
  }
}

static void sync_osk_state(dp_catalog_ui *ui) {
  if (!ui) return;
  int can_osk = (ui->pane == DP_CATALOG_VIEW_ROW && ui->search_active && !ui->search_in_results && !ui->quit_confirm_open);
  int want_open = 0;
  if (can_osk) {
    if (ui->input_mode == DP_UI_INPUT_PAD || ui->osk_manual_toggle) want_open = 1;
  } else {
    ui->osk_manual_toggle = 0;
  }
  dp_osk_ui_set_open(&ui->osk, want_open, ui->motion);
}

static int collect_systems(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  console_entry out[MAX_FILTER_CONSOLES]
) {
  int n = 0;
  if (!cat) return 0;
  for (uint32_t i = 0u; i < cat->count; i++) {
    const dp_catalog_game *g = &cat->games[i];
    if (!game_in_row(ui, g)) continue;
    const char *cid = g->console_id[0] ? g->console_id : g->platform;
    if (!cid || !cid[0]) cid = "other";

    int found = -1;
    for (int j = 0; j < n; j++) {
      if (ci_eq_s(out[j].id, cid)) {
        found = j;
        break;
      }
    }
    if (found >= 0) {
      out[found].count++;
    } else if (n < MAX_FILTER_CONSOLES) {
      memset(&out[n], 0, sizeof out[n]);
      snprintf(out[n].id, sizeof out[n].id, "%.23s", cid);
      const char *disp = canonical_console_name(cid, g->platform);
      snprintf(out[n].name, sizeof out[n].name, "%.63s", disp);
      out[n].count = 1;
      out[n].first_game_idx = (int)i;
      n++;
    }
  }
  for (int i = 0; i < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (ci_cmp_s(out[j].name, out[i].name) < 0) {
        console_entry tmp = out[i];
        out[i] = out[j];
        out[j] = tmp;
      }
    }
  }
  /* Make tab ends its systems row with Start a Dreamport (Launcher.astro:73) */
  if (ui && ui->tab_idx == 1 && n < MAX_FILTER_CONSOLES) {
    memset(&out[n], 0, sizeof out[n]);
    snprintf(out[n].id, sizeof out[n].id, "_start");
    snprintf(out[n].name, sizeof out[n].name, "Start a Dreamport");
    out[n].count = 0;
    out[n].first_game_idx = -1;
    n++;
  }
  return n;
}

static int game_matches_search(const dp_catalog_game *g, const char *query) {
  if (!query || !query[0]) return 1;
  if (ci_contains(g->title, query) ||
      ci_contains(g->platform, query) ||
      ci_contains(g->developer, query) ||
      ci_contains(g->publisher, query) ||
      ci_contains(g->year, query) ||
      ci_contains(g->game_id, query) ||
      ci_contains(g->console_id, query)) {
    return 1;
  }
  for (uint32_t i = 0u; i < g->extra_count; i++) {
    if (ci_contains(g->extras[i].name, query)) return 1;
  }
  return 0;
}

static int compare_game_sort(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  int ia,
  int ib,
  dp_catalog_sort sm
) {
  const dp_catalog_game *a = &cat->games[ia];
  const dp_catalog_game *b = &cat->games[ib];
  const dp_catalog_game_meta *ma = find_game_meta(ui, a);
  const dp_catalog_game_meta *mb = find_game_meta(ui, b);
  uint64_t lp_a = ma ? ma->last_played_ms : 0u;
  uint64_t lp_b = mb ? mb->last_played_ms : 0u;
  uint64_t pt_a = ma ? ma->play_time_sec : 0u;
  uint64_t pt_b = mb ? mb->play_time_sec : 0u;

  if (sm == DP_CATALOG_SORT_RECENT) {
    if (lp_a != lp_b) return (lp_a > lp_b) ? -1 : 1;
  } else if (sm == DP_CATALOG_SORT_PLAYTIME) {
    if (pt_a != pt_b) return (pt_a > pt_b) ? -1 : 1;
    if (lp_a != lp_b) return (lp_a > lp_b) ? -1 : 1;
  } else if (sm == DP_CATALOG_SORT_READY) {
    if (a->copies_ready != b->copies_ready) return a->copies_ready ? -1 : 1;
  }
  int cmp = dp_catalog_compare_titles(a->title, b->title);
  if (cmp != 0) return cmp;
  return ia - ib;
}

static int collect_visible_games(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  int *out_indices,
  int max_indices
) {
  if (!cat || cat->count == 0u || !out_indices || max_indices <= 0) return 0;
  int n = 0;
  for (uint32_t i = 0u; i < cat->count && n < max_indices; i++) {
    const dp_catalog_game *g = &cat->games[i];
    if (!game_in_row(ui, g)) continue;
    if (!ui->search_query[0]) {
      if (ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_CONTINUE) {
        const dp_catalog_game_meta *m = find_game_meta(ui, g);
        if (!m || m->last_played_ms == 0u) continue;
      } else if (ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_FAVORITES) {
        const dp_catalog_game_meta *m = find_game_meta(ui, g);
        if (!m || !m->favorite) continue;
      } else if (ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_ALL) {
        /* All Dreamports games in tab */
      } else if (ui->filter_console[0] && !ci_eq_s(ui->filter_console, "All")) {
        const char *cid = g->console_id[0] ? g->console_id : g->platform;
        if (!ci_eq_s(cid, ui->filter_console)) continue;
      }
    }
    if (!game_matches_search(g, ui->search_query)) continue;
    out_indices[n++] = (int)i;
  }
  if (n > 1 && ui->tab_idx == 0 && !ui->search_query[0]) {
    dp_catalog_sort sm = effective_sort_mode(ui);
    if (sm != DP_CATALOG_SORT_ALPHA) {
      /* In-place Shell sort: zero heap allocations, deterministic tie-breaking */
      for (int gap = n / 2; gap > 0; gap /= 2) {
        for (int i = gap; i < n; i++) {
          int tmp = out_indices[i];
          int j = i;
          while (j >= gap && compare_game_sort(ui, cat, tmp, out_indices[j - gap], sm) < 0) {
            out_indices[j] = out_indices[j - gap];
            j -= gap;
          }
          out_indices[j] = tmp;
        }
      }
    }
  }
  return n;
}

/* Stack-first visible index list lifting the old hardcoded 256-game cap cleanly. */
#define VIS_INLINE_CAP 256
typedef struct vis_list {
  int inline_buf[VIS_INLINE_CAP];
  int *data;
  int count;
} vis_list;

static int vis_list_collect(vis_list *vl, const dp_catalog_ui *ui, const dp_catalog *cat) {
  vl->data = vl->inline_buf;
  vl->count = 0;
  if (!cat || cat->count == 0u) return 0;
  int cap = VIS_INLINE_CAP;
  if (cat->count > (uint32_t)VIS_INLINE_CAP) {
    int *heap = (int *)malloc((size_t)cat->count * sizeof(int));
    if (heap) {
      vl->data = heap;
      cap = (int)cat->count;
    }
  }
  vl->count = collect_visible_games(ui, cat, vl->data, cap);
  return vl->count;
}

static void vis_list_free(vis_list *vl) {
  if (vl && vl->data && vl->data != vl->inline_buf) {
    free(vl->data);
  }
  if (vl) {
    vl->data = NULL;
    vl->count = 0;
  }
}

static int find_visible_pos(const int *vis, int vis_count, int real_idx) {
  for (int i = 0; i < vis_count; i++) {
    if (vis[i] == real_idx) return i;
  }
  return vis_count > 0 ? 0 : -1;
}

static int count_visible_games(const dp_catalog_ui *ui, const dp_catalog *cat, int find_idx, int *out_pos) {
  if (out_pos) *out_pos = -1;
  if (!cat || cat->count == 0u) return 0;
  vis_list vl;
  int n = vis_list_collect(&vl, ui, cat);
  if (out_pos && n > 0) {
    *out_pos = find_visible_pos(vl.data, n, find_idx);
  }
  vis_list_free(&vl);
  return n;
}

static int is_at_systems_level(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  console_entry systems[MAX_FILTER_CONSOLES],
  int *out_sys_count
) {
  int sc = collect_systems(ui, cat, systems);
  if (out_sys_count) *out_sys_count = sc;
  if (ui->tab_idx == 0 && !ui->search_query[0] && ui->shelf != DP_CATALOG_SHELF_SYSTEMS) {
    return 0;
  }
  /* a row starts with its systems, even with only one, as the site's does (#1168) */
  return ui->pane == DP_CATALOG_VIEW_ROW &&
         !ui->in_system_view &&
         sc >= 1 &&
         !ui->search_query[0] &&
         !ui->filter_console[0];
}

static int is_grid_active(const dp_catalog_ui *ui, int at_sys) {
  return (ui && ui->pane == DP_CATALOG_VIEW_ROW && ui->tab_idx == 0 && ui->grid_mode && !at_sys) ? 1 : 0;
}

static void canvas_dims(const dp_catalog_ui *ui, uint32_t **out_fb, int *out_w, int *out_h) {
  int use_dyn = (ui && ui->dyn_pixels && ui->canvas_w > 0 && ui->canvas_h > 0);
  if (out_fb) *out_fb = use_dyn ? ui->dyn_pixels : ((dp_catalog_ui *)ui)->pixels;
  if (out_w) *out_w = use_dyn ? ui->canvas_w : DP_CATALOG_WIDTH;
  if (out_h) *out_h = use_dyn ? ui->canvas_h : DP_CATALOG_HEIGHT;
}

static void format_nameplate_text(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  const console_entry *systems,
  int sys_count,
  int at_sys,
  const int *vis,
  int vis_count,
  char *l1, size_t l1_sz,
  char *l2, size_t l2_sz,
  char *l3, size_t l3_sz
) {
  l1[0] = '\0';
  l2[0] = '\0';
  l3[0] = '\0';

  if (at_sys && sys_count > 0) {
    int idx = ui->sys_sel;
    if (idx < 0 || idx >= sys_count) idx = 0;
    snprintf(l1, l1_sz, "%s", systems[idx].name);
    if (strcmp(systems[idx].id, "_start") == 0) {
      snprintf(l2, l2_sz, "Guide on GitHub");
    } else {
      snprintf(l2, l2_sz, "%d Dreamport%s", systems[idx].count, systems[idx].count == 1 ? "" : "s");
    }
    return;
  }
  if (vis_count <= 0 || !cat) {
    const char *help = "";
    snprintf(l1, l1_sz, "%s", empty_row_note(ui, cat, &help));
    snprintf(l2, l2_sz, "%s", help);
    return;
  }
  int vpos = find_visible_pos(vis, vis_count, ui->selected);
  const dp_catalog_game *g = &cat->games[vis[vpos]];
  snprintf(l1, l1_sz, "%.150s", g->title);
  if (ui->tab_idx == 1) {
    /* Make row nameplate shows Code ported and Gameplay proven (Slot.astro + entries.mjs numbersText) */
    char cp[32], gp[32];
    dp_proof_format_percent(g->ported, 1, cp, sizeof cp);
    dp_proof_format_percent(g->gameplay, 1, gp, sizeof gp);
    snprintf(l2, l2_sz, "Code ported %s \xC2\xB7 Gameplay proven %s", cp, gp);
    if (g->total_parts > 0u) {
      snprintf(l3, l3_sz, "%u of %u parts proven", (unsigned)g->proven_parts, (unsigned)g->total_parts);
    }
    return;
  }
  if (g->year[0]) {
    snprintf(l2, l2_sz, "%.90s \xC2\xB7 %.31s", g->platform, g->year);
  } else {
    snprintf(l2, l2_sz, "%.110s", g->platform);
  }
  {
    const dp_catalog_game_meta *meta = find_game_meta(ui, g);
    if (meta && (meta->play_time_sec > 0u || meta->last_played_ms > 0u)) {
      char dur[24], rel[32];
      format_play_duration(meta->play_time_sec, dur, sizeof dur);
      format_relative_played(ui->now_ms, meta->last_played_ms, rel, sizeof rel);
      size_t cur = strlen(l2);
      if (dur[0] && cur + 4u < l2_sz) {
        snprintf(l2 + cur, l2_sz - cur, "%s%s", cur ? " \xC2\xB7 " : "", dur);
        cur = strlen(l2);
      }
      if (rel[0] && cur + 4u < l2_sz) {
        snprintf(l2 + cur, l2_sz - cur, "%s%s", cur ? " \xC2\xB7 " : "", rel);
      }
    }
  }
  if (g->achievement_count > 0u) {
    const char *st = (g->achievement_status == DP_GAME_STATUS_MASTERED)
      ? " \xC2\xB7 Mastered"
      : ((g->achievement_status == DP_GAME_STATUS_BEATEN) ? " \xC2\xB7 Beaten" : "");
    snprintf(l3, l3_sz, "Trophies %u/%u%s",
             (unsigned)g->achievements_earned, (unsigned)g->achievement_count, st);
  }
}

/* A neighbour is drawn at this much of the chosen card's size (K in the site's launcher). */
#define SLOT_K ((double)DP_TOK_SLOT_NEIGHBOUR_PM / 1000.0)

/* Math.round, as the site's launcher rounds its measures. */
static int js_round(double v) {
  double f = v + 0.5;
  int n = (int)f;
  return ((double)n > f) ? n - 1 : n;
}

/* bezel() and tileH() of the site's launcher: a tile is a 16:10 picture inside a frame. */
static int tile_bezel(double s) {
  int b = js_round(s * ((double)DP_TOK_CARD_BEZEL_PM / 1000.0));
  return b < DP_TOK_CARD_BEZEL_MIN ? DP_TOK_CARD_BEZEL_MIN : b;
}

static int tile_height(double s) {
  int b = tile_bezel(s);
  return js_round((s - (double)(b * 2)) * ((double)DP_TOK_CARD_ASPECT_NUM / (double)DP_TOK_CARD_ASPECT_DEN) + (double)(b * 2));
}

/* the label's lines (.np-name, .np-detail) */
#define NP_NAME_LINE DP_TOK_NP_NAME_LINE_H
#define NP_DETAIL_LINE DP_TOK_NP_DETAIL_LINE_H

typedef struct slot_box {
  int x, y, w, h, bz;
} slot_box;

static void compute_layout(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  catalog_layout *lay
) {
  memset(lay, 0, sizeof *lay);
  int w = 0, h = 0;
  canvas_dims(ui, NULL, &w, &h);
  lay->w = w;
  lay->h = h;
  /* The rows' measures: layout() of the site's launcher, one to one. */
  int narrow = w < DP_TOK_BP_NARROW_W;
  int phone = w < DP_TOK_BP_PHONE_W;
  lay->top_h = narrow ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  lay->bot_h = narrow ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  int osk_reserve = (ui->pane == DP_CATALOG_VIEW_ROW && ui->osk.open) ? (dp_osk_ui_height(w, h) + 6) : 0;
  int stage_h = h - lay->top_h - lay->bot_h - osk_reserve;
  if (stage_h < 140) stage_h = 140;
  int cx = w / 2;

  /* Auto-width Nameplate measured up front so short windows can keep multi-line plates clear of the bottom bar. */
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);

  char l1[160], l2[160], l3[160];
  format_nameplate_text(ui, cat, systems, sys_count, at_sys, vl.data, vis_count,
                        l1, sizeof l1, l2, sizeof l2, l3, sizeof l3);
  vis_list_free(&vl);

  /*
   * .nameplate: as wide as what it holds and no wider than the window less 36, at least 42 high, with 5px over
   * and under, 8px before its key and 14px after its text, and 10px between the two. The name is 14px on an
   * 18px line and each line under it 11.5px on a 14px line, 1px apart. With nothing to open there is no key and
   * the text starts 14px in. Its frame is 2px outside all of that, as every frame is.
   */
  int tw1 = l1[0] ? dp_font_measure(DP_FONT_14, l1) : 0;
  int tw2 = l2[0] ? dp_font_measure(DP_FONT_11_5, l2) : 0;
  int tw3 = l3[0] ? dp_font_measure(DP_FONT_11_5, l3) : 0;
  int max_tw = tw1;
  if (tw2 > max_tw) max_tw = tw2;
  if (tw3 > max_tw) max_tw = tw3;

  int can_activate_empty = (!at_sys && vis_count == 0 && (!cat || cat->count == 0u));
  int key_w = (!at_sys && vis_count == 0 && !can_activate_empty) ? 0 : dp_ui_hint_width(DP_HINT_ACTIVATE, ui->input_mode);
  int before = key_w ? 8 + key_w + 10 : 14;
  int box_w = before + max_tw + 14;
  if (box_w > w - DP_TOK_COL_PAD_NARROW_X * 2) box_w = w - DP_TOK_COL_PAD_NARROW_X * 2;
  int np_text_w = box_w - before - 14;
  if (np_text_w < 0) np_text_w = 0;
  int l1_lines = l1[0] ? 1 : 0;
  if (l1[0] && tw1 > np_text_w && np_text_w > 0) {
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int wrapped = ins_wrap(DP_FONT_14, l1, (double)np_text_w, st, ln);
    if (wrapped >= 2) l1_lines = 2;
  }
  int text_h = l1_lines * NP_NAME_LINE;
  if (l2[0]) text_h += (text_h ? 1 : 0) + NP_DETAIL_LINE;
  if (l3[0]) text_h += (text_h ? 1 : 0) + NP_DETAIL_LINE;
  int box_h = 5 + text_h + 5;
  if (box_h < 42) box_h = 42;
  lay->np_w = box_w + DP_TOK_FRAME_PX * 2;
  lay->np_h = box_h + DP_TOK_FRAME_PX * 2;
  lay->np_x = cx - lay->np_w / 2;

  double s = (double)w * ((double)(phone ? DP_TOK_CARD_W_PHONE_PCT : DP_TOK_CARD_W_DESKTOP_PCT) / 100.0);
  /* a system's name stands over its Dreamports, so every row leaves that room over it */
  const int head = DP_TOK_STAGE_HEAD_H;
  while (s > (double)DP_TOK_CARD_MIN_W && tile_height(s) > stage_h - DP_TOK_STAGE_CLEAR_H - head) s -= 4.0;
  if (s < (double)DP_TOK_CARD_MIN_W) s = (double)DP_TOK_CARD_MIN_W;
  if (s > (double)DP_TOK_CARD_MAX_W) s = (double)DP_TOK_CARD_MAX_W;
  int cw = js_round(s);
  int ch = tile_height((double)cw);
  int bz = tile_bezel((double)cw);
  int cg = js_round((double)cw * ((double)DP_TOK_CARD_GAP_PM / 1000.0));
  if (cg < DP_TOK_CARD_GAP_MIN) cg = DP_TOK_CARD_GAP_MIN;
  int ca = js_round((double)cw * ((double)DP_TOK_CARD_ARM_PM / 1000.0));
  if (ca < DP_TOK_CARD_ARM_MIN) ca = DP_TOK_CARD_ARM_MIN;
  int rise = js_round((double)cw * ((double)DP_TOK_CARD_RISE_PM / 1000.0));

  /* the cursor, the tile and the label under it, centred between the bars */
  int block = head + ch + cg * 2 + DP_TOK_NP_GAP_BELOW_CURSOR + 42;
  int row_y = js_round((double)lay->top_h + (double)(stage_h - block) / 2.0 + (double)head + (double)cg +
                       (double)ch / 2.0 + (double)rise);
  int np_y = (row_y - rise - ch / 2) + ch + cg + DP_TOK_NP_GAP_BELOW_CURSOR - DP_TOK_FRAME_PX;
  int bot_limit = h - lay->bot_h - osk_reserve - 4;
  if (np_y + lay->np_h > bot_limit) {
    /* Multi-line nameplate on a short window: fit card and row_y to actual np_h so it never collides with bottom bar. */
    while (s > (double)DP_TOK_CARD_MIN_W) {
      int tc = tile_height(s);
      int tcg = js_round(s * ((double)DP_TOK_CARD_GAP_PM / 1000.0));
      if (tcg < DP_TOK_CARD_GAP_MIN) tcg = DP_TOK_CARD_GAP_MIN;
      if (head + tc + tcg * 2 + DP_TOK_NP_GAP_BELOW_CURSOR + lay->np_h <= stage_h - 4) break;
      s -= 4.0;
    }
    if (s < (double)DP_TOK_CARD_MIN_W) s = (double)DP_TOK_CARD_MIN_W;
    cw = js_round(s);
    ch = tile_height((double)cw);
    bz = tile_bezel((double)cw);
    cg = js_round((double)cw * ((double)DP_TOK_CARD_GAP_PM / 1000.0));
    if (cg < DP_TOK_CARD_GAP_MIN) cg = DP_TOK_CARD_GAP_MIN;
    ca = js_round((double)cw * ((double)DP_TOK_CARD_ARM_PM / 1000.0));
    if (ca < DP_TOK_CARD_ARM_MIN) ca = DP_TOK_CARD_ARM_MIN;
    rise = js_round((double)cw * ((double)DP_TOK_CARD_RISE_PM / 1000.0));
    block = head + ch + cg * 2 + DP_TOK_NP_GAP_BELOW_CURSOR + lay->np_h;
    row_y = js_round((double)lay->top_h + (double)(stage_h - block) / 2.0 + (double)head + (double)cg +
                     (double)ch / 2.0 + (double)rise);
    np_y = (row_y - rise - ch / 2) + ch + cg + DP_TOK_NP_GAP_BELOW_CURSOR - DP_TOK_FRAME_PX;
    if (np_y + lay->np_h > bot_limit) {
      int over = (np_y + lay->np_h) - bot_limit;
      int cur_top = (row_y - rise - ch / 2) - cg;
      int max_pull = cur_top - (lay->top_h + 2);
      if (max_pull < 0) max_pull = 0;
      int pull = over < max_pull ? over : max_pull;
      row_y -= pull;
      np_y -= pull;
    }
  }

  lay->card_w = cw;
  lay->card_h = ch;
  lay->bz = bz;
  lay->rise = rise;
  lay->cg = cg;
  lay->ca = ca;
  double side = (double)cw * ((double)DP_TOK_CARD_SIDE_PM / 1000.0);
  if (side < (double)DP_TOK_CARD_SIDE_MIN) side = (double)DP_TOK_CARD_SIDE_MIN;
  double next = (double)cw * ((double)DP_TOK_CARD_NEXT_PM / 1000.0);
  if (next < (double)DP_TOK_CARD_NEXT_MIN) next = (double)DP_TOK_CARD_NEXT_MIN;
  lay->d1 = (double)cw / 2.0 + (double)cg + side + (SLOT_K * (double)cw) / 2.0;
  lay->dn = SLOT_K * (double)cw + next;
  /* the row's place is kept in pixels of one step to the first neighbour */
  lay->card_step = js_round(lay->d1);
  lay->row_y = row_y;
  lay->center_x = (w - cw) / 2;
  lay->np_y = np_y;
  lay->np_key_w = key_w;
  lay->np_text_x = lay->np_x + DP_TOK_FRAME_PX + before;
  lay->np_text_y = lay->np_y + DP_TOK_FRAME_PX + (box_h - text_h) / 2;
  lay->np_text_w = np_text_w;
  lay->np_l1_lines = l1_lines;

  /* Top bar geometry */
  /*
   * The tabs stand on a ring measured in the width of one letter, as the font is monospaced (.tabs in the
   * site's styles): the ring, the step from one tab to the next, and how far in its outer edge fades.
   */
  lay->tabs_small = w <= DP_TOK_BP_NARROW_W;
  double chw = dp_font_ch(lay->tabs_small ? DP_FONT_SM : DP_FONT_13_5);
  if (chw < 1.0) chw = 1.0;
  double ring = 35.0, step = 12.0, fade = 7.5;
  if (w <= DP_TOK_BP_COMPACT_W) { ring = 27.0; step = 10.0; fade = 5.5; }
  else if (w <= DP_TOK_BP_TINY_W) { ring = 31.0; step = 10.5; fade = 6.5; }
  lay->tabs_ch = chw;
  lay->tabs_w = js_round(ring * chw);
  lay->tabs_h = 44;
  lay->tabs_step = js_round(step * chw);
  lay->tabs_fade = js_round(fade * chw);
  lay->tabs_x = cx - lay->tabs_w / 2;
  lay->tabs_y = (lay->top_h - lay->tabs_h) / 2;

  /* L/R (keys) or LB/RB / L1/R1 (controller) beside the tabs (.shoulder); hidden on touch and <= 509px wide */
  int sh_gap = lay->tabs_small ? 6 : 8;
  lay->shoulders = (w > 509 && ui->input_mode != DP_UI_INPUT_TOUCH);
  if (ui->input_mode == DP_UI_INPUT_PAD) {
    lay->btn_l_w = dp_ui_pad_chip_width("LB");
    lay->btn_r_w = dp_ui_pad_chip_width("RB");
    lay->btn_l_h = 20;
    lay->btn_r_h = 20;
  } else {
    lay->btn_l_w = lay->tabs_small ? 30 : 32;
    lay->btn_l_h = lay->tabs_small ? 24 : 26;
    lay->btn_r_w = lay->btn_l_w;
    lay->btn_r_h = lay->btn_l_h;
  }
  lay->btn_l_x = lay->tabs_x - sh_gap - lay->btn_l_w;
  lay->btn_l_y = (lay->top_h - lay->btn_l_h) / 2;
  lay->btn_r_x = lay->tabs_x + lay->tabs_w + sh_gap;
  lay->btn_r_y = (lay->top_h - lay->btn_r_h) / 2;

  dp_font_style tab_face = lay->tabs_small ? DP_FONT_12_BOLD : DP_FONT_13_5_BOLD;
  int tab_pad = lay->tabs_small ? 10 : 14;
  int t0_w = dp_font_measure(tab_face, "Dreamports") + tab_pad;
  int t1_w = dp_font_measure(tab_face, "Make") + tab_pad;
  float slide = ui->tab_anim_offset;
  int shift = (int)(((float)(-ui->tab_idx) + slide) * (float)lay->tabs_step);
  lay->tab0_w = t0_w;
  lay->tab0_h = 34;
  lay->tab0_x = cx + shift - t0_w / 2;
  lay->tab0_y = lay->tabs_y + 5;

  lay->tab1_w = t1_w;
  lay->tab1_h = 34;
  lay->tab1_x = cx + shift + lay->tabs_step - t1_w / 2;
  lay->tab1_y = lay->tabs_y + 5;

  /* Bound search_w cleanly on narrow windows so 320px never overlaps dolphin mark or sound toggle. */
  int sw_max = w - 124;
  if (sw_max > 420) sw_max = 420;
  if (sw_max < 160) sw_max = 160;
  lay->search_w = w - 260;
  if (lay->search_w < 240) lay->search_w = 240;
  if (lay->search_w > 420) lay->search_w = 420;
  if (lay->search_w > sw_max) lay->search_w = sw_max;
  lay->search_h = 34;
  lay->search_x = cx - lay->search_w / 2;
  lay->search_y = (lay->top_h - lay->search_h) / 2;
  /* .search-end: its hint, a 6px gap and an 11px cross, with 6px each side, 3px in from the field's edge */
  {
    int end_hw = dp_ui_hint_width(DP_HINT_BACK, ui->input_mode);
    lay->search_end_w = 6 + (end_hw > 0 ? end_hw + 6 : 0) + 11 + 6;
  }
  lay->search_end_h = 24;
  lay->search_end_x = lay->search_x + lay->search_w - 2 - 3 - lay->search_end_w;
  lay->search_end_y = lay->search_y + (lay->search_h - lay->search_end_h) / 2;
  if (ui->search_active && ui->input_mode != DP_UI_INPUT_PAD && lay->search_w >= 200) {
    lay->osk_btn_w = 24;
    lay->osk_btn_h = 24;
    lay->osk_btn_x = lay->search_end_x - 4 - lay->osk_btn_w;
    lay->osk_btn_y = lay->search_end_y;
  }

  /* .status, as every screen's top bar has it (ui_draw.c) */
  {
    dp_ui_status_box st;
    dp_ui_status_layout_for(w, lay->top_h, ui->pad_connected, ui->input_mode, &st);
    lay->sound_key = st.key;
    lay->btn_sound_x = st.x;
    lay->btn_sound_y = st.y;
    lay->btn_sound_w = st.w;
    lay->btn_sound_h = st.h;
    lay->pad_x = st.pad_x;
    lay->pad_w = st.pad_w;
  }

  /* Bottom corner buttons: [Back] [Settings] [About] left, [Get] [Profile] [Search] right.
     Collapse to icon-only below 560px or when left + right widths exceed w - 48 so 6 corners fit even at 320px. */
  lay->corner_h = DP_TOK_CORNER_H;
  lay->corner_y = h - lay->bot_h + (lay->bot_h - lay->corner_h) / 2;
  lay->show_back = (ui->pane == DP_CATALOG_VIEW_INSPECT) ||
    (ui->pane == DP_CATALOG_VIEW_ROW && sys_count >= 1 && ui->filter_console[0] != '\0' && !ui->search_query[0]);
  dp_ui_input_mode cmode = ui->input_mode;
  if (ui->pane == DP_CATALOG_VIEW_ROW && w < DP_TOK_BP_NARROW_W && cmode != DP_UI_INPUT_TOUCH) {
    lay->corners_icon_only = 1;
    cmode = DP_UI_INPUT_TOUCH;
  }
  for (int pass = 0; pass < 2; pass++) {
    int edge_pad = (w <= 360 && lay->corners_icon_only) ? 10 : DP_TOK_COL_PAD_NARROW_X;
    int cgap = (w <= 360 && lay->corners_icon_only) ? 6 : 10;
    int lx = edge_pad;
    if (lay->show_back) {
      lay->btn_back_x = lx;
      lay->btn_back_w = dp_ui_corner_width_for(DP_HINT_BACK, cmode);
      lx += lay->btn_back_w + cgap;
    } else {
      lay->btn_back_x = 0;
      lay->btn_back_w = 0;
    }
    lay->btn_set_x = lx;
    lay->btn_set_w = dp_ui_corner_width_for(DP_HINT_SETTINGS, cmode);
    lx += lay->btn_set_w + cgap;
    lay->btn_about_x = lx;
    lay->btn_about_w = dp_ui_corner_width_for(DP_HINT_ABOUT, cmode);
    int left_total = (lay->btn_about_x + lay->btn_about_w) - edge_pad;

    int rx = w - edge_pad;
    if (!ui->search_active) {
      lay->btn_find_w = dp_ui_corner_width_for(DP_HINT_SEARCH, cmode);
      lay->btn_find_x = rx - lay->btn_find_w;
      rx -= lay->btn_find_w + cgap;
    } else {
      lay->btn_find_w = 0;
      lay->btn_find_x = 0;
    }
    lay->btn_prof_w = dp_ui_corner_width_for(DP_HINT_PROFILE, cmode);
    lay->btn_prof_x = rx - lay->btn_prof_w;
    rx -= lay->btn_prof_w + cgap;

    lay->btn_get_w = dp_ui_corner_width_for(DP_HINT_GET, cmode);
    lay->btn_get_x = rx - lay->btn_get_w;
    int right_total = (w - edge_pad) - lay->btn_get_x;

    if (pass == 0 && ui->pane == DP_CATALOG_VIEW_ROW && cmode != DP_UI_INPUT_TOUCH &&
        left_total + right_total > w - 48) {
      lay->corners_icon_only = 1;
      cmode = DP_UI_INPUT_TOUCH;
      continue;
    }
    break;
  }

  /* Dreamports Shelf/View Strip (hidden on Make tab, Search, Inspect, or empty catalog) */
  lay->shelf_show = (ui->pane == DP_CATALOG_VIEW_ROW && ui->tab_idx == 0 && !ui->search_active && cat && cat->count > 0u);
  if (lay->shelf_show) {
    lay->shelf_y = lay->top_h + (h < 500 ? 6 : 10);
    lay->shelf_h = 34;
    int rec_cnt = 0, fav_cnt = 0;
    catalog_count_meta(ui, cat, &rec_cnt, &fav_cnt);

    int sc = 0;
    if (rec_cnt > 0) {
      lay->shelf_ids[sc] = DP_CATALOG_SHELF_CONTINUE;
      snprintf(lay->shelf_labels[sc], sizeof lay->shelf_labels[sc], "Continue");
      sc++;
    }
    lay->shelf_ids[sc] = DP_CATALOG_SHELF_SYSTEMS;
    snprintf(lay->shelf_labels[sc], sizeof lay->shelf_labels[sc], "Systems");
    sc++;
    lay->shelf_ids[sc] = DP_CATALOG_SHELF_ALL;
    snprintf(lay->shelf_labels[sc], sizeof lay->shelf_labels[sc], "All");
    sc++;
    lay->shelf_ids[sc] = DP_CATALOG_SHELF_FAVORITES;
    if (fav_cnt > 0) snprintf(lay->shelf_labels[sc], sizeof lay->shelf_labels[sc], "Favorites (%d)", fav_cnt);
    else snprintf(lay->shelf_labels[sc], sizeof lay->shelf_labels[sc], "Favorites");
    sc++;
    lay->shelf_seg_count = sc;
    lay->shelf_has_right = !at_sys;
    lay->view_icon_only = (w < 640);

    int strip_max_w = (w < 1080 ? w : 1080) - (w < 420 ? 24 : 40);
    if (strip_max_w < 260) strip_max_w = w - 16;

    /* Right controls: Sort button + Row | Grid 2-segment toggle */
    int right_w = 0;
    if (lay->shelf_has_right) {
      dp_catalog_sort sm = effective_sort_mode(ui);
      int drop_prefix = (w < 640);
      int tiny_sort = (w < 420);
      if (sm == DP_CATALOG_SORT_RECENT) {
        snprintf(lay->sort_label, sizeof lay->sort_label, "%s",
                 tiny_sort ? "Rec" : (drop_prefix ? "Recent" : "Sort: Recent"));
      } else if (sm == DP_CATALOG_SORT_PLAYTIME) {
        snprintf(lay->sort_label, sizeof lay->sort_label, "%s",
                 tiny_sort ? "Played" : (drop_prefix ? "Most played" : "Sort: Most played"));
      } else if (sm == DP_CATALOG_SORT_READY) {
        snprintf(lay->sort_label, sizeof lay->sort_label, "%s",
                 tiny_sort ? "Ready" : (drop_prefix ? "Ready" : "Sort: Ready first"));
      } else {
        snprintf(lay->sort_label, sizeof lay->sort_label, "%s",
                 drop_prefix ? "A-Z" : "Sort: A-Z");
      }
      dp_font_style sfont = (w < 480) ? DP_FONT_11 : DP_FONT_12_5;
      lay->btn_sort_w = dp_font_measure(sfont, lay->sort_label) + (w < 480 ? 14 : 20);
      if (lay->btn_sort_w < 44) lay->btn_sort_w = 44;

      if (lay->view_icon_only) {
        lay->btn_view_w = 2 + 30 + 2 + 30 + 2; /* 66px: two 30px icon cells + outer & divider */
      } else {
        int rw = 14 + 5 + dp_font_measure(DP_FONT_12_5, "Row") + 16;
        int gw = 14 + 5 + dp_font_measure(DP_FONT_12_5, "Grid") + 16;
        int cell = rw > gw ? rw : gw;
        if (cell < 58) cell = 58;
        lay->btn_view_w = 2 + cell + 2 + cell + 2;
      }
      right_w = lay->btn_sort_w + 8 + lay->btn_view_w;
    }

    /* Measure shelf segments; fall back to compact labels on tight narrow widths so strip never overlaps */
    lay->shelf_compact_font = (w < 480);
    for (int compact_pass = 0; compact_pass < 2; compact_pass++) {
      if (compact_pass == 1) {
        lay->shelf_compact_font = 1;
        for (int i = 0; i < sc; i++) {
          if (lay->shelf_ids[i] == DP_CATALOG_SHELF_CONTINUE) snprintf(lay->shelf_labels[i], sizeof lay->shelf_labels[i], "Cont");
          else if (lay->shelf_ids[i] == DP_CATALOG_SHELF_SYSTEMS) snprintf(lay->shelf_labels[i], sizeof lay->shelf_labels[i], "Sys");
          else if (lay->shelf_ids[i] == DP_CATALOG_SHELF_ALL) snprintf(lay->shelf_labels[i], sizeof lay->shelf_labels[i], "All");
          else if (fav_cnt > 0) snprintf(lay->shelf_labels[i], sizeof lay->shelf_labels[i], "Fav (%d)", fav_cnt);
          else snprintf(lay->shelf_labels[i], sizeof lay->shelf_labels[i], "Fav");
        }
      }
      dp_font_style sh_font = lay->shelf_compact_font ? DP_FONT_11 : DP_FONT_12_5;
      int pad = (compact_pass == 1) ? 10 : ((w < 640) ? 14 : 22);
      int total_inner = 0;
      for (int i = 0; i < sc; i++) {
        int tw = dp_font_measure(sh_font, lay->shelf_labels[i]);
        int sw = tw + pad + (i > 0 ? 2 : 0);
        lay->shelf_seg_widths[i] = sw;
        total_inner += sw;
      }
      lay->shelf_seg_w = total_inner + DP_TOK_FRAME_PX * 2;
      int need = lay->shelf_seg_w + (lay->shelf_has_right ? (10 + right_w) : 0);
      if (need <= strip_max_w || compact_pass == 1) break;
    }

    /* Shrink proportionally if still wider than strip_max_w on ultra-narrow 320px viewports */
    {
      int avail_seg = strip_max_w - (lay->shelf_has_right ? (8 + right_w) : 0);
      if (avail_seg > 80 && lay->shelf_seg_w > avail_seg) {
        int target_inner = avail_seg - DP_TOK_FRAME_PX * 2;
        int cur_inner = lay->shelf_seg_w - DP_TOK_FRAME_PX * 2;
        int acc = 0;
        for (int i = 0; i < sc; i++) {
          int sw = (i == sc - 1) ? (target_inner - acc) : ((lay->shelf_seg_widths[i] * target_inner) / cur_inner);
          if (sw < 20) sw = 20;
          lay->shelf_seg_widths[i] = sw;
          acc += sw;
        }
        lay->shelf_seg_w = acc + DP_TOK_FRAME_PX * 2;
      }
    }

    int strip_x = (w - strip_max_w) / 2;
    if (!lay->shelf_has_right) {
      lay->shelf_seg_x = (w - lay->shelf_seg_w) / 2;
    } else {
      lay->shelf_seg_x = strip_x;
      lay->btn_view_x = strip_x + strip_max_w - lay->btn_view_w;
      lay->btn_sort_x = lay->btn_view_x - 8 - lay->btn_sort_w;
    }
    lay->shelf_total_stops = sc + (lay->shelf_has_right ? 2 : 0);
  }
}

/* ---------- How things move: the site's lengths and curves, told by the clock ---------- */

#define MOVE_ROW_MS DP_TOK_MS_ROW_GLIDE        /* .slot's transform, on --glide */
#define MOVE_GRAB_MS DP_TOK_MS_CURSOR_GRAB   /* grab() */
#define MOVE_GLOW_WAIT_MS DP_TOK_MS_GLOW_WAIT /* .slot.is-sel .glow's delay */
#define MOVE_GLOW_MS DP_TOK_MS_GLOW_FADE     /* .glow's opacity */
#define MOVE_BUMP_MS DP_TOK_MS_BUMP          /* bump() */
#define MOVE_TAB_MS DP_TOK_MS_TAB_RING       /* the tabs' ring */
#define MOVE_PLATE_MS DP_TOK_MS_PLATE_GLIDE  /* updatePlate()'s glide */
#define MOVE_PLATE_TEXT_MS DP_TOK_MS_PLATE_TEXT
#define MOVE_SWAP_OUT_MS DP_TOK_MS_SWAP_OUT  /* .row.out-l */
#define MOVE_SWAP_IN_MS DP_TOK_MS_SWAP_IN    /* .row's translate */
#define MOVE_SWAP_FADE_MS DP_TOK_MS_SWAP_FADE /* .row's opacity */
/* a game's page (openView(), closeView(), viewIn(), viewOut(), heroBack(), startShow()) */
#define PAGE_HERO_IN_MS DP_TOK_MS_HERO_IN    /* the picture's flight from its card, cubic-bezier(.2,.9,.3,1) */
#define PAGE_HERO_OUT_MS DP_TOK_MS_HERO_OUT  /* and back, cubic-bezier(.3,0,.2,1) */
#define PAGE_PART_MS DP_TOK_MS_VIEW_PART_IN  /* each part's way in, cubic-bezier(.2,.9,.25,1) */
#define PAGE_PART_WAIT_MS DP_TOK_MS_VIEW_PART_WAIT /* before the first part, and between one and the next */
#define PAGE_PART_OUT_MS DP_TOK_MS_VIEW_PART_OUT   /* each part's way out, cubic-bezier(.4,0,1,1) */
#define PAGE_MENU_MS DP_TOK_MS_VIEW_MENU_FADE      /* the menu's fade under the page */
#define PAGE_CALM_IN_MS DP_TOK_MS_VIEW_CALM_IN     /* Calm: the whole page fades in */
#define PAGE_CALM_OUT_MS DP_TOK_MS_VIEW_CALM_OUT   /* and out */
#define PAGE_CALM_ROW_MS DP_TOK_MS_VIEW_CALM_ROW   /* Calm: the row is back this long after the page starts to go */
#define PAGE_OPEN_ALL_MS (PAGE_PART_WAIT_MS * 3u + PAGE_PART_MS)
/* a page's parts: its picture, the box to tick with Play, its words, and Back */
#define PAGE_HERO 1
#define PAGE_GATE 2
#define PAGE_WORDS 4
#define PAGE_BACK 8
#define PAGE_ALL 15

/* cubic-bezier(x1, y1, x2, y2) at `t` of the way through, as CSS has it */
static double ease_bezier(double x1, double y1, double x2, double y2, double t) {
  if (t <= 0.0) return 0.0;
  if (t >= 1.0) return 1.0;
  double lo = 0.0, hi = 1.0, s = t;
  for (int i = 0; i < 24; i++) {
    double x = 3.0 * (1.0 - s) * (1.0 - s) * s * x1 + 3.0 * (1.0 - s) * s * s * x2 + s * s * s;
    if (x < t) lo = s; else hi = s;
    s = (lo + hi) / 2.0;
  }
  return 3.0 * (1.0 - s) * (1.0 - s) * s * y1 + 3.0 * (1.0 - s) * s * s * y2 + s * s * s;
}

static double ease_glide(double t) {
  return ease_bezier((double)DP_TOK_GLIDE_X1_PM / 1000.0, (double)DP_TOK_GLIDE_Y1_PM / 1000.0,
                     (double)DP_TOK_GLIDE_X2_PM / 1000.0, (double)DP_TOK_GLIDE_Y2_PM / 1000.0, t);
} /* --glide */
static double ease_css(double t) { return ease_bezier(0.25, 0.1, 0.25, 1.0, t); }   /* ease */
static double ease_out(double t) { return ease_bezier(0.0, 0.0, 0.58, 1.0, t); }    /* ease-out */
static double ease_in(double t) { return ease_bezier(0.42, 0.0, 1.0, 1.0, t); }     /* ease-in */
static double ease_linear(double t) { return t <= 0.0 ? 0.0 : (t >= 1.0 ? 1.0 : t); }  /* linear */

/* how far a fold's arrow has turned, 0 shut to 1 open, `open` being where it rests now */
static double turn_level(const dp_catalog_turn *t, int open, double (*ease)(double)) {
  double rest = open ? 1.0 : 0.0;
  if (!t || t->ms == 0u || t->dur == 0u || t->ms - 1u >= t->dur) return rest;
  return (double)t->from + (rest - (double)t->from) * ease((double)(t->ms - 1u) / (double)t->dur);
}

/* a fold that rested `was_open` is pressed: its arrow turns from wherever it is to the other end, over `full` ms for
   the whole way and the part of that for the part of the way back; `at_once` (Calm, where the site turns it at once)
   puts it there */
static void turn_start(dp_catalog_turn *t, int was_open, uint32_t full, double (*ease)(double), int at_once) {
  double now = turn_level(t, was_open, ease);
  double way = was_open ? now : 1.0 - now;
  t->from = (float)now;
  t->dur = (uint32_t)((double)full * way + 0.5);
  t->ms = (at_once || t->dur == 0u) ? 0u : 1u;
}

static void turn_tick(dp_catalog_turn *t, uint32_t dt_ms) {
  if (t->ms > 0u && (t->ms += dt_ms) - 1u >= t->dur) t->ms = 0u;
}

/* one that follows a state, such as a tab's colour as it is chosen or pointed at: a change of `aim` starts it towards
   the new end, and the first state it is given shows at once */
static void turn_aim(dp_catalog_turn *t, int aim, uint32_t full, double (*ease)(double), int at_once) {
  aim = aim ? 1 : 0;
  if (!t->ready) {
    t->ready = 1;
    t->aim = aim;
    t->ms = 0u;
    return;
  }
  if (aim == t->aim) return;
  turn_start(t, t->aim, full, ease, at_once);
  t->aim = aim;
}

/* how far a game's picture is from its card (0) to its place on the page (1) */
static double page_hero_in(uint32_t ms) {
  return ms >= PAGE_HERO_IN_MS ? 1.0 : ease_bezier(0.2, 0.9, 0.3, 1.0, (double)ms / (double)PAGE_HERO_IN_MS);
}
static double page_hero_level(const dp_catalog_ui *ui) {
  if (ui->page_phase == 1) return page_hero_in(ui->page_ms);
  if (ui->page_phase != 2) return 1.0;
  if (ui->page_ms >= PAGE_HERO_OUT_MS) return 0.0;
  return page_hero_in(ui->page_open_ms) * (1.0 - ease_bezier(0.3, 0.0, 0.2, 1.0, (double)ui->page_ms / (double)PAGE_HERO_OUT_MS));
}
/* how far part `i` (0 the words, 1 the box and Play, 2 Back) has come in, `ms` into the opening */
static double page_part_in(int i, uint32_t ms) {
  uint32_t wait = PAGE_PART_WAIT_MS * (uint32_t)(i + 1);
  if (ms < wait) return -1.0; /* not yet begun: it does not show */
  if (ms - wait >= PAGE_PART_MS) return 1.0;
  return ease_bezier(0.2, 0.9, 0.25, 1.0, (double)(ms - wait) / (double)PAGE_PART_MS);
}
/* where part `i` is right now: how strong it shows, of 255, and how far from its place it stands */
static void page_part_place(const dp_catalog_ui *ui, int W, int H, int i, int *opacity, int *dx, int *dy) {
  double m = (double)(W < H ? W : H);
  double d = floor(fmin(fmax(m * 0.04, 12.0), 32.0) + 0.5);
  double d2 = floor(fmin(fmax(m * 0.02, 6.0), 16.0) + 0.5);
  double e = page_part_in(i, ui->page_phase == 1 ? ui->page_ms : (ui->page_phase == 2 ? ui->page_open_ms : PAGE_OPEN_ALL_MS));
  double o = e < 0.0 ? 0.0 : e;
  double k = e < 0.0 ? 1.0 : 1.0 - e;
  double x = i == 0 ? d * 2.0 * k : 0.0;
  double y = i == 0 ? 0.0 : d * k;
  if (ui->page_phase == 2) {
    double out = ui->page_ms >= PAGE_PART_OUT_MS ? 1.0 : ease_bezier(0.4, 0.0, 1.0, 1.0, (double)ui->page_ms / (double)PAGE_PART_OUT_MS);
    o *= 1.0 - out;
    x *= 1.0 - out;
    y = y * (1.0 - out) + d2 * out;
  }
  *opacity = (int)(o * 255.0 + 0.5);
  *dx = js_round(x);
  *dy = js_round(y);
}

/* how strong the chosen card's light is, of 256: dark for 80 ms, then fading in over 450, with Calm motion too, as
   .glow's transition has no calm rule */
static int glow_level(const dp_catalog_ui *ui) {
  if (ui->glow_ms <= MOVE_GLOW_WAIT_MS) return 0;
  return (int)(ease_css((double)(ui->glow_ms - MOVE_GLOW_WAIT_MS) / (double)MOVE_GLOW_MS) * 256.0 + 0.5);
}

/* how strong the light of the card just left still is, of 256 */
static int glow_old_level(const dp_catalog_ui *ui) {
  if (ui->glow_old < 0) return 0;
  double left = 1.0 - ease_css((double)ui->glow_old_ms / (double)MOVE_GLOW_MS);
  return (int)((double)ui->glow_old_from * left + 0.5);
}

#define MOVE_LIFT_MS DP_TOK_MS_LIFT_FADE /* .lift's opacity */
#define LIFT_DIM 140                     /* .slot:not(.is-sel) .lift: 0.55 */

/* how strong the card at `place` in the row shows, of 255, `chosen` being the chosen one's place: full, or 0.55 for the
   rest, and fading between the two for 300 ms after another is chosen (.lift's transition, which Calm motion keeps) */
static int lift_level(const dp_catalog_ui *ui, int place, int chosen) {
  int rest = place == chosen ? 255 : LIFT_DIM;
  if (ui->lift_ms == 0u) return rest;
  double t = ease_css((double)(ui->lift_ms - 1u) / (double)MOVE_LIFT_MS);
  if (place == chosen) return ui->lift_from[0] + (int)((double)(255 - ui->lift_from[0]) * t + 0.5);
  if (place == ui->lift_old) return ui->lift_from[1] + (int)((double)(LIFT_DIM - ui->lift_from[1]) * t - 0.5);
  return LIFT_DIM;
}

/* how far the row stands from its place while it bumps at an end: out and back, 0.07 of a card */
static int bump_shift(const dp_catalog_ui *ui, const catalog_layout *lay) {
  if (ui->bump_ms == 0u) return 0;
  double p = ease_bezier(0.3, 0.7, 0.3, 1.0, (double)(ui->bump_ms - 1u) / (double)MOVE_BUMP_MS);
  double there = p < 0.5 ? p * 2.0 : 2.0 - p * 2.0;
  return js_round(-(double)ui->bump_dir * (double)lay->card_w * 0.07 * there);
}

#define MOVE_SHAKE_MS DP_TOK_MS_EMPTY_SHAKE
#define MOVE_NUDGE_MS DP_TOK_MS_GATE_NUDGE
#define MOVE_EXTRA_MS DP_TOK_MS_EXTRA_PANEL
#define MK_OTHERS_OPEN_MS DP_TOK_MS_OTHERS_OPEN
#define MK_OTHERS_CLOSE_MS DP_TOK_MS_OTHERS_CLOSE
#define MK_OTHERS_SETTLE_MS (DP_TOK_MS_OTHERS_BAR + DP_TOK_MS_OTHERS_BAR_WAIT + DP_TOK_MS_OTHERS_ROW_STAGGER * 5u + 10u)

/* 300 ms horizontal card shake when activating an empty/unopenable slot (nope() in the site's first launcher) */
static int shake_shift(const dp_catalog_ui *ui, const catalog_layout *lay) {
  if (!ui || ui->shake_ms == 0u || ui->motion == DP_MOTION_CALM) return 0;
  double p = (double)(ui->shake_ms - 1u) / (double)MOVE_SHAKE_MS;
  if (p >= 1.0) return 0;
  /* nope()'s keyframes stand evenly along the whole 0.3 s, which eases in and out once, not each third */
  double e = ease_bezier(0.42, 0.0, 0.58, 1.0, p);
  double k = 0.0;
  if (e < 1.0 / 3.0) {
    k = -e * 3.0;
  } else if (e < 2.0 / 3.0) {
    k = -1.0 + 2.0 * (e - 1.0 / 3.0) * 3.0;
  } else {
    k = 1.0 - (e - 2.0 / 3.0) * 3.0;
  }
  return js_round(k * (double)lay->card_w * 0.03);
}

/* 360 ms horizontal checkbox nudge when clicking locked Play (.gate-nudge in global.css) */
static int nudge_shift(const dp_catalog_ui *ui) {
  if (!ui || ui->nudge_ms == 0u || ui->motion == DP_MOTION_CALM) return 0;
  double p = (double)(ui->nudge_ms - 1u) / (double)MOVE_NUDGE_MS;
  if (p >= 1.0) return 0;
  double k = 0.0;
  if (p < 0.25) {
    k = -ease_css(p / 0.25);
  } else if (p < 0.75) {
    k = -1.0 + 2.0 * ease_css((p - 0.25) / 0.50);
  } else {
    k = 1.0 - ease_css((p - 0.75) / 0.25);
  }
  return js_round(k * 6.0);
}

static uint32_t col_with_alpha(uint32_t rgba, uint8_t a) {
  if (a == 255u) return rgba;
  uint32_t orig_a = (rgba >> 24) & 0xFFu;
  uint32_t na = (orig_a * (uint32_t)a + 127u) / 255u;
  return (na << 24) | (rgba & 0x00FFFFFFu);
}

static int mk_others_visible(const dp_catalog_ui *ui) {
  return ui && (ui->ins_others_open || ui->mk_others_dir == -1);
}

static double mk_others_frac(const dp_catalog_ui *ui) {
  if (!ui) return 0.0;
  if (ui->mk_others_dir == 1) {
    double p = (double)ui->mk_others_ms / (double)MK_OTHERS_OPEN_MS;
    if (p > 1.0) p = 1.0;
    return ease_glide(p);
  }
  if (ui->mk_others_dir == -1) {
    double p = (double)ui->mk_others_ms / (double)MK_OTHERS_CLOSE_MS;
    if (p > 1.0) p = 1.0;
    return 1.0 - ease_glide(p);
  }
  return ui->ins_others_open ? 1.0 : 0.0;
}

/* what decides which row shows, taken from `ui` and put back into it */
static void row_state_take(const dp_catalog_ui *ui, dp_catalog_row_state *s) {
  s->tab_idx = ui->tab_idx;
  s->in_system_view = ui->in_system_view;
  s->search_active = ui->search_active;
  s->selected = ui->selected;
  s->sys_sel = ui->sys_sel;
  s->cam_x = ui->cam_x;
  memcpy(s->filter_console, ui->filter_console, sizeof s->filter_console);
  memcpy(s->search_query, ui->search_query, sizeof s->search_query);
}

static void row_state_put(dp_catalog_ui *ui, const dp_catalog_row_state *s) {
  ui->tab_idx = s->tab_idx;
  ui->in_system_view = s->in_system_view;
  ui->search_active = s->search_active;
  ui->selected = s->selected;
  ui->sys_sel = s->sys_sel;
  ui->cam_x = s->cam_x;
  memcpy(ui->filter_console, s->filter_console, sizeof ui->filter_console);
  memcpy(ui->search_query, s->search_query, sizeof ui->search_query);
}

/* how strong the row shows, of 255, and how far to the side it stands, while it gives way to another: out to one
   side and gone in 170 ms, then the new one in from the other side, 7% of the screen (.row.out-l, .row.in-r) */
static void swap_place(const dp_catalog_ui *ui, int w, int *opacity, int *dx) {
  *opacity = 255;
  *dx = 0;
  double far = (double)w * 0.07;
  if (ui->swap_phase == 1) {
    double t = ease_in((double)ui->swap_ms / (double)MOVE_SWAP_OUT_MS);
    *opacity = (int)(255.0 * (1.0 - t) + 0.5);
    *dx = js_round(-(double)ui->swap_dir * far * t);
  } else if (ui->swap_phase == 2) {
    *opacity = (int)(255.0 * ease_css((double)ui->swap_ms / (double)MOVE_SWAP_FADE_MS) + 0.5);
    *dx = js_round((double)ui->swap_dir * far * (1.0 - ease_glide((double)ui->swap_ms / (double)MOVE_SWAP_IN_MS)));
  }
}

/* the end of the row: it bumps, and nothing else moves (bump()) */
static void bump_row(dp_catalog_ui *ui, int dir) {
  ui->last_sound = DP_UI_SND_EDGE;
  if (ui->motion == DP_MOTION_CALM) return;
  ui->bump_ms = 1u;
  ui->bump_dir = dir;
}

/*
 * Where slot `i` of a row is and how big, with the row's place at `cam_x`: place() and slotX() of the
 * site's launcher. The chosen one is whole and raised; a neighbour shrinks to SLOT_K as it leaves the middle.
 */
static void slot_place(const catalog_layout *lay, int i, float cam_x, slot_box *out) {
  double d = (double)i - (lay->card_step > 0 ? (double)cam_x / (double)lay->card_step : 0.0);
  double a = d < 0.0 ? -d : d;
  double sign = d < 0.0 ? -1.0 : 1.0;
  double x = a <= 1.0 ? sign * a * lay->d1 : sign * (lay->d1 + (a - 1.0) * lay->dn);
  double near = a < 1.0 ? a : 1.0;
  double k = 1.0 - (1.0 - SLOT_K) * near;
  double y = -(double)lay->rise * (1.0 - near);
  out->w = js_round((double)lay->card_w * k);
  out->h = js_round((double)lay->card_h * k);
  out->bz = js_round((double)lay->bz * k);
  if (out->bz < 2) out->bz = 2;
  /* the middle of the window is at w / 2, as the chosen card's own left edge has it */
  out->x = lay->center_x + js_round(x + (double)(lay->card_w - out->w) / 2.0);
  out->y = js_round((double)lay->row_y + y - (double)out->h / 2.0);
}

static void sync_selected_game_id(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui) return;
  if (cat && ui->selected >= 0 && (uint32_t)ui->selected < cat->count) {
    snprintf(ui->selected_game_id, sizeof ui->selected_game_id, "%.127s", cat->games[ui->selected].game_id);
  } else {
    ui->selected_game_id[0] = '\0';
  }
}

static void clamp_state(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (cat) ui->cat = cat;
  if (ui->search_active && !ui->search_query[0]) ui->search_in_results = 0;
  sync_shelf_defaults(ui, cat);
  if (ui->tab_idx != 0 || ui->search_active || ui->pane != DP_CATALOG_VIEW_ROW || !cat || cat->count == 0u) {
    ui->shelf_focused = 0;
  }

  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = collect_systems(ui, cat, systems);
  if (ui->sys_sel < 0) ui->sys_sel = 0;
  if (sys_count > 0 && ui->sys_sel >= sys_count) ui->sys_sel = 0;

  if (ui->in_system_view && ui->filter_console[0]) {
    int still_exists = 0;
    if (strcmp(ui->filter_console, "_start") != 0) {
      for (int i = 0; i < sys_count; i++) {
        if (strcmp(systems[i].id, "_start") != 0 && ci_eq_s(systems[i].id, ui->filter_console)) {
          still_exists = 1;
          break;
        }
      }
    }
    if (!still_exists) {
      ui->in_system_view = 0;
      ui->filter_console[0] = '\0';
      ui->filter_idx = 0;
    }
  }

  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);
  if (vis_count <= 0) {
    vis_list_free(&vl);
    ui->selected = 0;
    ui->list_scroll = 0;
    ui->detail_item = 0;
    ui->extra_sel = 0;
    ui->ins_scroll = 0;
    ui->ins_scroll_vis = 0.0;
    ui->ins_scroll_thumb_ms = 0u;
    ui->pane = DP_CATALOG_VIEW_ROW;
    return;
  }
  int vpos = find_visible_pos(vl.data, vis_count, ui->selected);
  ui->selected = vl.data[vpos];
  ui->list_scroll = vpos;
  vis_list_free(&vl);

  /* a game's page: its focus on one of its stops, and its picked extra one it has */
  const dp_catalog_game *g = &cat->games[ui->selected];
  sync_selected_game_id(ui, cat);
  int nstops = ins_stop_count(ui, g);
  int max_detail = nstops > 0 ? nstops - 1 : 0;
  if (ui->detail_item < 0) ui->detail_item = 0;
  if (ui->detail_item > max_detail) ui->detail_item = max_detail;
  if (ui->extra_sel < 0 || (uint32_t)ui->extra_sel >= g->extra_count) ui->extra_sel = 0;
  if (ui->ins_lang_idx < 0 || (g->version_count > 0u && (uint32_t)ui->ins_lang_idx >= g->version_count)) ui->ins_lang_idx = 0;
}

static uint32_t blend_over(uint32_t bg, uint32_t fg, uint8_t a) {
  if (a == 0u) return bg;
  if (a == 255u) return fg;
  uint32_t inv = 255u - (uint32_t)a;
  uint32_t r = (((fg & 0xFFu) * a) + ((bg & 0xFFu) * inv)) / 255u;
  uint32_t g = ((((fg >> 8) & 0xFFu) * a) + (((bg >> 8) & 0xFFu) * inv)) / 255u;
  uint32_t b = ((((fg >> 16) & 0xFFu) * a) + (((bg >> 16) & 0xFFu) * inv)) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static uint32_t rgba_with_alpha(uint32_t rgba, uint8_t alpha) {
  uint32_t a = ((rgba >> 24) & 0xFFu) * (uint32_t)alpha / 255u;
  return (a << 24) | (rgba & 0x00FFFFFFu);
}

static int edge_opacity(int px, int w, int base_alpha) {
  /* the row fades away at the window's sides: 14% of it, 6% on a narrow one (.row's mask) */
  int fade = (w * (w <= 640 ? 6 : 14)) / 100;
  if (fade <= 1) return base_alpha;
  int dist = px < (w - 1 - px) ? px : (w - 1 - px);
  if (dist >= fade) return base_alpha;
  if (dist <= 0) return 0;
  return (base_alpha * dist) / fade;
}

#define ROUND_LIGHT 512
static const dp_canvas_pic *round_light(void) {
  static uint8_t s_light[ROUND_LIGHT * ROUND_LIGHT];
  static dp_canvas_pic s_pic;
  if (!s_pic.key) {
    for (int y = 0; y < ROUND_LIGHT; y++) {
      for (int x = 0; x < ROUND_LIGHT; x++) {
        float dx = (float)(2 * x + 1 - ROUND_LIGHT) / (float)ROUND_LIGHT, dy = (float)(2 * y + 1 - ROUND_LIGHT) / (float)ROUND_LIGHT;
        float fall = 1.0f - sqrtf(dx * dx + dy * dy);
        s_light[y * ROUND_LIGHT + x] = fall > 0.0f ? (uint8_t)(fall * 255.0f + 0.5f) : 0u;
      }
    }
    const dp_canvas_pic pic = { dp_canvas_key(), 0u, DP_CANVAS_KEPT | DP_CANVAS_SMOOTH, ROUND_LIGHT, ROUND_LIGHT, ROUND_LIGHT,
                                NULL, s_light };
    s_pic = pic;
  }
  return &s_pic;
}

static void draw_glow_halo(
  dp_catalog_ui *ui,
  uint32_t *fb,
  int w,
  int h,
  int cx,
  int cy,
  int rx,
  int ry,
  uint32_t glow_col,
  int max_alpha,
  int level /* how far its light has faded in, of 256 */
) {
  if (rx <= 0 || ry <= 0 || max_alpha <= 0 || level <= 0) return;
  if (level > 256) level = 256;
  if (rx * 2 + 1 > DP_CATALOG_GLOW_MAX_W) rx = (DP_CATALOG_GLOW_MAX_W - 1) / 2;
  if (ry * 2 + 1 > DP_CATALOG_GLOW_MAX_H) ry = (DP_CATALOG_GLOW_MAX_H - 1) / 2;
  int gw = rx * 2 + 1;
  if (dp_canvas_on(fb)) {
    /* one round light, which the graphics card stretches to every size it moves through */
    (void)dp_canvas_pic_fit(fb, w, h, cx - rx, cy - ry, gw, ry * 2 + 1, round_light(), glow_col,
                            (max_alpha * level + 128) / 256);
    return;
  }
  int x0 = cx - rx; if (x0 < 0) x0 = 0;
  int y0 = cy - ry; if (y0 < 0) y0 = 0;
  int x1 = cx + rx; if (x1 >= w) x1 = w - 1;
  int y1 = cy + ry; if (y1 >= h) y1 = h - 1;

  dp_catalog_glow_slot *slot = NULL;
  for (int i = 0; i < DP_CATALOG_GLOW_SLOTS; i++) {
    if (ui->glow_cache[i].rx == rx &&
        ui->glow_cache[i].ry == ry &&
        ui->glow_cache[i].max_alpha == max_alpha) {
      slot = &ui->glow_cache[i];
      break;
    }
  }
  if (!slot) {
    static int next_slot = 0;
    slot = &ui->glow_cache[next_slot % DP_CATALOG_GLOW_SLOTS];
    next_slot = (next_slot + 1) % DP_CATALOG_GLOW_SLOTS;
    slot->rx = rx;
    slot->ry = ry;
    slot->max_alpha = max_alpha;
    for (int oy = -ry; oy <= ry; oy++) {
      float dy = (float)oy / (float)ry;
      uint8_t *arow = slot->alpha + (size_t)(oy + ry) * (size_t)gw;
      for (int ox = -rx; ox <= rx; ox++) {
        float dx = (float)ox / (float)rx;
        float d2 = dx * dx + dy * dy;
        if (d2 >= 1.0f) {
          arow[ox + rx] = 0u;
        } else {
          /* radial-gradient(closest-side, var(--g), transparent): it fades evenly from the middle to the edge */
          float fall = 1.0f - sqrtf(d2);
          int a = (int)(fall * (float)max_alpha + 0.5f);
          arow[ox + rx] = a > 0 ? (uint8_t)a : 0u;
        }
      }
    }
  }
  for (int y = y0; y <= y1; y++) {
    const uint8_t *arow = slot->alpha + (size_t)(y - (cy - ry)) * (size_t)gw;
    uint32_t *row = fb + (size_t)y * (size_t)w;
    for (int x = x0; x <= x1; x++) {
      uint8_t a = (uint8_t)(((int)arow[x - (cx - rx)] * level) >> 8);
      if (a > 0u) row[x] = blend_over(row[x], glow_col, a);
    }
  }
}

/* Pictures at the size they show, for the graphics card: a recording's frame, and a still too large for the slots below.
   One to a picture, made again as its size or its frame changes. */
#define SCALED_PICS 6
static struct {
  const uint32_t *src;
  int sw, sh, dw, dh;
  uint32_t src_gen;
  uint32_t used;
  uint64_t key;
  uint32_t gen;
  uint32_t *px;
  size_t cap;
} s_scaled[SCALED_PICS];
static uint32_t s_scaled_tick;

static void scaled_forget(void) {
  for (int i = 0; i < SCALED_PICS; i++) {
    free(s_scaled[i].px);
    memset(&s_scaled[i], 0, sizeof s_scaled[i]);
  }
}

/* draws `src` at `dw` by `dh` on a picture whose list is open (canvas.h), sample for sample as it's drawn by hand;
   `opaque` as a recording's frame is. Returns 0 when it isn't open. */
static int canvas_scaled(uint32_t *fb, int fb_w, int fb_h, int dx, int dy, int dw, int dh, const dp_media_frame *src,
                         uint32_t src_gen, int opaque, int opacity) {
  if (!dp_canvas_on(fb)) return 0;
  if (src->width <= 0 || src->height <= 0 || dx >= fb_w || dy >= fb_h || dx + dw <= 0 || dy + dh <= 0) return 1;
  int at = 0;
  for (int i = 0; i < SCALED_PICS; i++) {
    if (s_scaled[i].src == src->pixels) {
      at = i;
      break;
    }
    if (s_scaled[i].used < s_scaled[at].used) at = i;
  }
  s_scaled[at].used = ++s_scaled_tick;
  if (s_scaled[at].src != src->pixels || s_scaled[at].sw != src->width || s_scaled[at].sh != src->height ||
      s_scaled[at].dw != dw || s_scaled[at].dh != dh || s_scaled[at].src_gen != src_gen) {
    size_t n = (size_t)dw * (size_t)dh;
    if (n > s_scaled[at].cap) {
      uint32_t *px = (uint32_t *)realloc(s_scaled[at].px, n * sizeof(uint32_t));
      if (!px) return 1;
      s_scaled[at].px = px;
      s_scaled[at].cap = n;
    }
    for (int y = 0; y < dh; y++) {
      const uint32_t *srow = src->pixels + (size_t)((y * src->height) / dh) * (size_t)src->width;
      uint32_t *drow = s_scaled[at].px + (size_t)y * (size_t)dw;
      for (int x = 0; x < dw; x++) drow[x] = srow[(x * src->width) / dw] | (opaque ? 0xFF000000u : 0u);
    }
    if (!s_scaled[at].key) s_scaled[at].key = dp_canvas_key();
    s_scaled[at].gen++;
    s_scaled[at].src = src->pixels;
    s_scaled[at].sw = src->width;
    s_scaled[at].sh = src->height;
    s_scaled[at].dw = dw;
    s_scaled[at].dh = dh;
    s_scaled[at].src_gen = src_gen;
  }
  const dp_canvas_pic pic = { s_scaled[at].key, s_scaled[at].gen, 0, dw, dh, dw, s_scaled[at].px, NULL };
  return dp_canvas_pic_at(fb, fb_w, fb_h, dx, dy, &pic, 0, 0, dw, dh, 0u, opacity);
}

static const dp_catalog_thumb_slot *get_cached_thumb(
  dp_catalog_ui *ui,
  const dp_media_frame *src,
  int dw,
  int dh
) {
  if (!ui || !src || !src->pixels || dw <= 0 || dh <= 0 ||
      dw > DP_CATALOG_THUMB_MAX_W || dh > DP_CATALOG_THUMB_MAX_H) {
    return NULL;
  }
  ui->cache_tick++;
  dp_catalog_thumb_slot *slot = NULL;
  dp_catalog_thumb_slot *lru = &ui->thumb_cache[0];
  for (int i = 0; i < DP_CATALOG_THUMB_SLOTS; i++) {
    dp_catalog_thumb_slot *cand = &ui->thumb_cache[i];
    if (cand->src_pixels == src->pixels &&
        cand->src_w == src->width &&
        cand->src_h == src->height &&
        cand->dst_w == dw &&
        cand->dst_h == dh &&
        cand->corner_radius == 0) {
      slot = cand;
      break;
    }
    if (cand->last_used < lru->last_used) lru = cand;
  }
  if (!slot) {
    slot = lru;
    slot->src_pixels = src->pixels;
    slot->src_w = src->width;
    slot->src_h = src->height;
    slot->dst_w = dw;
    slot->dst_h = dh;
    slot->corner_radius = 0;
    if (!slot->canvas_key) slot->canvas_key = dp_canvas_key();
    slot->canvas_gen++;
    for (int ry = 0; ry < dh; ry++) {
      int sy = (ry * src->height) / dh;
      if (sy >= src->height) sy = src->height - 1;
      const uint32_t *srow = src->pixels + (size_t)sy * (size_t)src->width;
      uint32_t *trow = slot->pixels + (size_t)ry * (size_t)dw;
      for (int rx = 0; rx < dw; rx++) {
        int sx = (rx * src->width) / dw;
        if (sx >= src->width) sx = src->width - 1;
        trow[rx] = srow[sx];
      }
    }
  }
  slot->last_used = ui->cache_tick;
  return slot;
}

static void blit_thumb_opacity(
  dp_catalog_ui *ui,
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int dx,
  int dy,
  int dw,
  int dh,
  const dp_media_frame *src,
  int opacity
) {
  if (!src || !src->pixels || dw <= 0 || dh <= 0 || opacity <= 0) return;
  const dp_catalog_thumb_slot *slot = get_cached_thumb(ui, src, dw, dh);
  int x0 = dx < 0 ? 0 : dx;
  int y0 = dy < 0 ? 0 : dy;
  int x1 = dx + dw > fb_w ? fb_w : dx + dw;
  int y1 = dy + dh > fb_h ? fb_h : dy + dh;
  if (!slot) {
    if (src->width <= 0 || src->height <= 0) return;
    if (canvas_scaled(fb, fb_w, fb_h, dx, dy, dw, dh, src, 0u, 0, opacity)) return;
    for (int y = y0; y < y1; y++) {
      int sy = ((y - dy) * src->height) / dh;
      if (sy >= src->height) sy = src->height - 1;
      const uint32_t *srow = src->pixels + (size_t)sy * (size_t)src->width;
      uint32_t *drow = fb + (size_t)y * (size_t)fb_w;
      for (int x = x0; x < x1; x++) {
        int sx = ((x - dx) * src->width) / dw;
        if (sx >= src->width) sx = src->width - 1;
        uint32_t sp = srow[sx];
        int eff_a = ((int)(sp >> 24) * opacity) / 255;
        if (eff_a <= 0) continue;
        if (eff_a >= 255) drow[x] = sp | 0xFF000000u;
        else drow[x] = blend_over(drow[x], sp, (uint8_t)eff_a);
      }
    }
    return;
  }
  const dp_canvas_pic pic = { slot->canvas_key, slot->canvas_gen, 0, dw, dh, dw, slot->pixels, NULL };
  if (dp_canvas_pic_at(fb, fb_w, fb_h, dx, dy, &pic, 0, 0, dw, dh, 0u, opacity)) return;
  for (int y = y0; y < y1; y++) {
    const uint32_t *srow = slot->pixels + (size_t)(y - dy) * (size_t)dw;
    uint32_t *drow = fb + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      uint32_t sp = srow[x - dx];
      int eff_a = ((int)(sp >> 24) * opacity) / 255;
      if (eff_a <= 0) continue;
      if (eff_a >= 255) drow[x] = sp | 0xFF000000u;
      else drow[x] = blend_over(drow[x], sp, (uint8_t)eff_a);
    }
  }
}

/* ---------- The chosen game wakes up: its recording plays over its still (wakeRow(), play(), stop(), scan() and
   showExtra() in the site's first launcher; .screen .clip and .scan in src/styles/global.css) ---------- */

#define CLIP_WAKE_MS ((uint32_t)DP_TOK_MS_WAKE_WAIT) /* wakeRow(): a moment after the row settles on a game */
#define CLIP_FIRST_WAKE_MS 400u /* the first, once the menu is ready: wakeRow(400) */
#define CLIP_DRAG_WAKE_MS 320u  /* while a finger drags the row: wakeRow(320) */
#define CLIP_EXTRA_MS 180u      /* showExtra(): the picked extra's recording plays this long after the pick */
#define CLIP_FADE_MS 180u       /* .screen .clip { transition: opacity 0.18s linear } */
#define CLIP_LIFT_MS 70u        /* .view .show-tile .screen:not(.is-awake) .clip: a page's recording leaves faster */
#define CLIP_DROP_MS 240u       /* stop() lets it go this long after it starts to fade */
#define CLIP_SCAN_MS ((uint32_t)DP_TOK_MS_SCAN) /* scan() */
#define CLIP_STEPS 4            /* frames decoded at most in one look, so a slow moment skips ahead rather than stalls */
#define CLIP_NONE 0xFFFFFFFFu   /* clip_wait_ms: the screen waiting has no recording this launcher plays */

static int clip_active(const dp_ui_clip *c) {
  return c && (c->video != NULL || c->async_video != NULL);
}

static int clip_has_frame(const dp_ui_clip *c) {
  if (!c) return 0;
  if (c->async_video) return c->async_ready ? 1 : 0;
  return c->video && dp_video_current(c->video) >= 0;
}

static uint32_t s_clip_gen;

static void clip_free(dp_ui_clip *c) {
  dp_video_close(c->video);
  dp_video_async_close(c->async_video);
  free(c->rgba);
  memset(c, 0, sizeof *c);
  c->game = -1;
}

static void clip_move(dp_ui_clip *to, dp_ui_clip *from) {
  clip_free(to);
  *to = *from;
  memset(from, 0, sizeof *from);
  from->game = -1;
}

static int clip_is(const dp_ui_clip *c, int game, int page, const char *name) {
  return clip_active(c) && c->game == game && c->page == page && strcmp(c->name, name) == 0;
}

/* starts a recording from its first frame, not showing until it wakes */
static int clip_open(const dp_catalog_ui *ui, const dp_catalog *cat, dp_ui_clip *c, int game, int page, const char *name) {
  clip_free(c);
  char path[DP_CATALOG_PATH_MAX];
  if (!dp_catalog_media_path(cat, name, ".h264.mp4", path, sizeof path)) return 0;
  if (ui && ui->async_video_enabled) {
    dp_video_async *av = dp_video_async_open(path, NULL, 0u);
    if (!av) return 0;
    c->async_video = av;
    c->rgba_frame = -1;
    c->game = game;
    c->page = page;
    snprintf(c->name, sizeof c->name, "%s", name);
    c->fade_ms = CLIP_FADE_MS;
    return 1;
  }
  dp_video *v = dp_video_open(path, NULL, 0u);
  if (!v) return 0;
  uint32_t *px = (uint32_t *)malloc((size_t)dp_video_width(v) * (size_t)dp_video_height(v) * sizeof(uint32_t));
  if (!px) {
    dp_video_close(v);
    return 0;
  }
  c->video = v;
  c->rgba = px;
  c->rgba_frame = -1;
  c->game = game;
  c->page = page;
  snprintf(c->name, sizeof c->name, "%s", name);
  c->fade_ms = CLIP_FADE_MS;
  return 1;
}

static void clip_wake(dp_ui_clip *c, int scan) {
  if (!clip_has_frame(c)) return;
  c->awake = 1;
  c->fade_ms = CLIP_FADE_MS;
  c->asleep_ms = 0u;
  if (scan) c->scan_ms = 1u;
}

/* fades out over `fade_ms`, or with 0 stays as it is until it goes */
static void clip_sleep(dp_ui_clip *c, uint32_t fade_ms) {
  if (!clip_active(c) || c->asleep_ms) return;
  c->awake = 0;
  c->fade_ms = fade_ms;
  c->asleep_ms = 1u;
  c->scan_ms = 0u;
}

static void clip_step(dp_ui_clip *c, uint32_t dt_ms) {
  if (!clip_active(c)) return;
  if (c->async_video) {
    if (!c->frozen) {
      c->t_ms += dt_ms;
      dp_video_async_advance(c->async_video, c->t_ms);
    }
    dp_video_async_frame af;
    /* stopped, it stays on the frame it had, though the one it was after may only be ready now */
    int pr = c->frozen && c->async_ready ? 0 : dp_video_async_poll_frame(c->async_video, &af);
    if (pr < 0) {
      clip_free(c);
      return;
    }
    if (pr > 0 && af.rgba && af.width > 0 && af.height > 0) {
      size_t need = (size_t)af.width * (size_t)af.height;
      if (c->async_w != af.width || c->async_h != af.height || !c->rgba) {
        uint32_t *np = (uint32_t *)realloc(c->rgba, need * sizeof(uint32_t));
        if (np) {
          c->rgba = np;
          c->async_w = af.width;
          c->async_h = af.height;
          c->rgba_frame = -1;
        }
      }
      if (c->rgba && c->rgba_frame != af.frame_index) {
        memcpy(c->rgba, af.rgba, need * sizeof(uint32_t));
        c->rgba_gen = ++s_clip_gen;
        c->rgba_frame = af.frame_index;
      }
      if (c->rgba) c->async_ready = 1;
    }
  } else if (!c->frozen) {
    c->t_ms += dt_ms;
    (void)dp_video_seek(c->video, dp_video_frame_at(c->video, c->t_ms), CLIP_STEPS);
  }
  float d = c->fade_ms ? (float)dt_ms / (float)c->fade_ms : 1.0f;
  if (c->awake) c->level = c->level + d > 1.0f ? 1.0f : c->level + d;
  else if (c->asleep_ms && c->fade_ms) c->level = c->level - d < 0.0f ? 0.0f : c->level - d;
  if (c->scan_ms && (c->scan_ms += dt_ms) >= CLIP_SCAN_MS) c->scan_ms = 0u;
  if (c->asleep_ms && (c->asleep_ms += dt_ms) > CLIP_DROP_MS) clip_free(c);
}

/* the frame on show, as pixels the way a still is */
static const dp_media_frame *clip_frame(dp_ui_clip *c, dp_media_frame *out) {
  if (!c) return NULL;
  if (c->async_video) {
    if (!c->async_ready || !c->rgba || c->async_w <= 0 || c->async_h <= 0) return NULL;
    out->pixels = c->rgba;
    out->width = c->async_w;
    out->height = c->async_h;
    return out;
  }
  int cur = c->video ? dp_video_current(c->video) : -1;
  if (cur < 0) return NULL;
  if (c->rgba_frame != cur) {
    dp_video_to_rgba(c->video, c->rgba, dp_video_width(c->video));
    c->rgba_frame = cur;
    c->rgba_gen = ++s_clip_gen;
  }
  out->pixels = c->rgba;
  out->width = dp_video_width(c->video);
  out->height = dp_video_height(c->video);
  return out;
}

/* draws a frame as blit_thumb_opacity() draws a still in the same place, sample for sample, so it sits on its still */
static void blit_live(uint32_t *fb, int fb_w, int fb_h, int dx, int dy, int dw, int dh, const dp_media_frame *src,
                      uint32_t src_gen, int opacity) {
  if (!src || !src->pixels || dw <= 0 || dh <= 0 || opacity <= 0) return;
  if (canvas_scaled(fb, fb_w, fb_h, dx, dy, dw, dh, src, src_gen, 1, opacity)) return;
  int x0 = dx < 0 ? 0 : dx;
  int y0 = dy < 0 ? 0 : dy;
  int x1 = dx + dw > fb_w ? fb_w : dx + dw;
  int y1 = dy + dh > fb_h ? fb_h : dy + dh;
  for (int y = y0; y < y1; y++) {
    int sy = ((y - dy) * src->height) / dh;
    if (sy >= src->height) sy = src->height - 1;
    const uint32_t *srow = src->pixels + (size_t)sy * (size_t)src->width;
    uint32_t *drow = fb + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) {
      int sx = ((x - dx) * src->width) / dw;
      if (sx >= src->width) sx = src->width - 1;
      uint32_t sp = srow[sx];
      if (opacity >= 255) drow[x] = sp | 0xFF000000u;
      else drow[x] = blend_over(drow[x], sp, (uint8_t)opacity);
    }
  }
}

/* object-fit: cover, as ins_draw_cover() takes a still: the middle of a taller picture */
static dp_media_frame cover_view(const dp_media_frame *src, int sw, int sh) {
  dp_media_frame view = *src;
  if (sw <= 0 || sh <= 0 || src->width <= 0 || src->height <= 0) return view;
  double want = (double)sh / (double)sw;
  double has = (double)src->height / (double)src->width;
  if (has > want) {
    int keep = js_round((double)src->width * want);
    if (keep < 1) keep = 1;
    int cut = (src->height - keep) / 2;
    view.pixels = src->pixels + (size_t)cut * (size_t)src->width;
    view.height = keep;
  }
  return view;
}

/* .scan: a band 22% of the screen high, clear at its top, 0.34 white at 90% of the way down and 0.9 below that,
   from just above the screen to past its foot in 540 ms on cubic-bezier(.4,0,.3,1), fading over the last 18% */
static void draw_scan(uint32_t *fb, int fb_w, int fb_h, int sx, int sy, int sw, int sh, uint32_t ms, int opacity) {
  if (!ms || ms >= CLIP_SCAN_MS || sw <= 0 || sh <= 0) return;
  double p = ease_bezier(0.4, 0.0, 0.3, 1.0, (double)ms / (double)CLIP_SCAN_MS);
  double band = (double)sh * 0.22;
  double shift, alpha = 1.0;
  if (p <= 0.82) {
    shift = -1.0 + 5.2 * (p / 0.82);
  } else {
    shift = 4.2 + 0.35 * ((p - 0.82) / 0.18);
    alpha = 1.0 - (p - 0.82) / 0.18;
  }
  double top = (double)sy + shift * band;
  int y0 = (int)floor(top) < sy ? sy : (int)floor(top);
  int y1 = (int)ceil(top + band) > sy + sh ? sy + sh : (int)ceil(top + band);
  if (y0 < 0) y0 = 0;
  if (y1 > fb_h) y1 = fb_h;
  int x0 = sx < 0 ? 0 : sx;
  int x1 = sx + sw > fb_w ? fb_w : sx + sw;
  for (int y = y0; y < y1; y++) {
    double f = ((double)y + 0.5 - top) / band; /* 0 at the band's top, 1 at its foot */
    if (f < 0.0 || f >= 1.0) continue;
    double a = f < 0.9 ? 0.34 * (f / 0.9) : 0.9;
    int ai = (int)(a * alpha * (double)opacity + 0.5);
    if (ai <= 0) continue;
    if (dp_canvas_rect(fb, fb_w, fb_h, x0, y, x1 - x0, 1, 0x00FFFFFFu | ((uint32_t)(ai > 255 ? 255 : ai) << 24))) continue;
    uint32_t *row = fb + (size_t)y * (size_t)fb_w;
    for (int x = x0; x < x1; x++) row[x] = blend_over(row[x], 0xFFFFFFFFu, (uint8_t)(ai > 255 ? 255 : ai));
  }
}

/* what plays on a screen: the recordings for that game's card (page 0) or page (page 1), over whatever is under them */
static void draw_clips(dp_catalog_ui *ui, uint32_t *fb, int fb_w, int fb_h, int game, int page, int sx, int sy,
                       int sw, int sh, int opacity, int cover) {
  dp_ui_clip *order[3] = { &ui->clip_held, &ui->clip_old, &ui->clip_now };
  for (int i = 0; i < 3; i++) {
    dp_ui_clip *c = order[i];
    /* the row's recording, carried with the picture, shows on the page */
    int here = clip_active(c) && c->game == game && (c->page == page || (page && c == &ui->clip_held));
    if (!here || c->level <= 0.0f) continue;
    dp_media_frame f;
    if (!clip_frame(c, &f)) continue;
    dp_media_frame view = cover ? cover_view(&f, sw, sh) : f;
    blit_live(fb, fb_w, fb_h, sx, sy, sw, sh, &view, c->rgba_gen, (int)(c->level * (float)opacity + 0.5f));
  }
  for (int i = 0; i < 3; i++) {
    dp_ui_clip *c = order[i];
    if (clip_active(c) && c->game == game && c->page == page && c->scan_ms) draw_scan(fb, fb_w, fb_h, sx, sy, sw, sh, c->scan_ms, opacity);
  }
}

static void draw_emblem_screen(
  uint32_t *fb,
  int fb_w,
  int fb_h,
  int sx,
  int sy,
  int sw,
  int sh,
  int opacity
) {
  /* Tile.astro .emblem gradient #bfe5ff -> #ecf7ff + centered pixel star. */
  for (int row = 0; row < sh; row++) {
    int ry = sy + row;
    if (ry < 0 || ry >= fb_h) continue;
    float t = (sh > 1) ? (float)row / (float)(sh - 1) : 0.0f;
    uint8_t r = (uint8_t)(191.0f + (236.0f - 191.0f) * t + 0.5f);
    uint8_t g = (uint8_t)(229.0f + (247.0f - 229.0f) * t + 0.5f);
    uint8_t b = 255u;
    uint32_t c = ((uint32_t)opacity << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    dp_ui_blend_rect(fb, fb_w, fb_h, sx, ry, sw, 1, c);
  }
  /* Tile.astro .e-star: public/images/star.png (20x22) at 20% of the screen's width, centered. */
  int star_w = js_round((double)sw * 0.20);
  if (star_w < 1) star_w = 1;
  int star_h = js_round((double)star_w * (double)DP_UI_STAR_H / (double)DP_UI_STAR_W);
  if (star_h < 1) star_h = 1;
  dp_ui_draw_star(fb, fb_w, fb_h, sx + (sw - star_w) / 2, sy + (sh - star_h) / 2, star_w, star_h, opacity);
}

static void draw_game_tile(
  dp_catalog_ui *ui,
  uint32_t *fb,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  const dp_catalog_game *g,
  int game_idx,
  const slot_box *box,
  int is_focused,
  int hovered,
  int opacity,
  int light /* its light's strength, of 256 */
) {
  int cx = box->x;
  int cy = box->y;
  if (light > 0) {
    uint32_t accent = g->has_glow ? g->glow_rgba : pal->sky;
    int max_a = (int)(pal->glow_o * 255.0f + 0.5f);
    /* .glow: 32% past the card each side and 48% above and below, so half of that box is 0.82 and 0.98 of it */
    draw_glow_halo(ui, fb, lay->w, lay->h,
                   cx + box->w / 2, cy + box->h / 2,
                   js_round(box->w * 0.82), js_round(box->h * 0.98),
                   accent, max_a, light);
  }

  /* a neighbour is seen through, as the site's is: what is behind it shows; hovering the hero card brightens its frame */
  uint32_t border = rgba_with_alpha(hovered ? pal->sky : pal->line, (uint8_t)opacity);
  uint32_t fill = rgba_with_alpha(pal->paper, (uint8_t)opacity);
  dp_ui_draw_notched_box(fb, lay->w, lay->h, cx, cy, box->w, box->h, fill, border, 2);

  int sx = cx + box->bz;
  int sy = cy + box->bz;
  int sw = box->w - box->bz * 2;
  int sh = box->h - box->bz * 2;

  if (g->preview.frame_count > 0u) {
    uint32_t fi = 0u;
    if (is_focused && ui->motion == DP_MOTION_FULL && g->preview.frame_count > 1u) {
      uint32_t d = g->preview.frame_delay_ms ? g->preview.frame_delay_ms : 110u;
      fi = (uint32_t)((ui->anim_ms / (uint64_t)d) % (uint64_t)g->preview.frame_count);
    }
    blit_thumb_opacity(ui, fb, lay->w, lay->h, sx, sy, sw, sh, &g->preview.frames[fi], opacity);
  } else {
    draw_emblem_screen(fb, lay->w, lay->h, sx, sy, sw, sh, opacity);
  }
  /* its recording, once it has woken, and the light passing down it */
  draw_clips(ui, fb, lay->w, lay->h, game_idx, 0, sx, sy, sw, sh, opacity, 0);

  /* Subtle copy-readiness badge in bottom-right of screen on Dreamports tab */
  if (ui->tab_idx == 0 && sw >= 100 && sh >= 64 && opacity >= 110) {
    uint8_t bg_a = (uint8_t)((226 * opacity) / 255);
    uint8_t fg_a = (uint8_t)opacity;
    uint32_t pill_bg = rgba_with_alpha(pal->paper, bg_a);
    uint32_t pill_bd = rgba_with_alpha(pal->line, fg_a);
    if (is_focused && sw >= 180) {
      const char *lbl = g->copies_ready ? "Ready" : "Needs copy";
      int tw = dp_font_measure(DP_FONT_11, lbl);
      int icon_w = g->copies_ready ? 6 : 8;
      int pw = 6 + icon_w + 5 + tw + 6;
      int ph = 18;
      if (pw + 12 <= sw) {
        int px = sx + sw - pw - 6;
        int py = sy + sh - ph - 6;
        dp_ui_draw_notched_box(fb, lay->w, lay->h, px + 1, py + 1, pw - 2, ph - 2, pill_bg, pill_bd, 1);
        if (g->copies_ready) {
          dp_ui_blend_rect(fb, lay->w, lay->h, px + 6, py + (ph - 6) / 2, 6, 6, rgba_with_alpha(pal->ok, fg_a));
        } else {
          dp_ui_draw_pixel_icon(fb, lay->w, lay->h, px + 6, py + (ph - 7) / 2, 1, DP_ICON_LOCK,
                                rgba_with_alpha(pal->dim, fg_a));
        }
        dp_font_draw(fb, lay->w, lay->h, px + 6 + icon_w + 5, py + dp_font_line_top(DP_FONT_11, ph),
                     DP_FONT_11, rgba_with_alpha(g->copies_ready ? pal->ink : pal->dim, fg_a), lbl);
      }
    } else if (g->copies_ready) {
      int bw = 12, bh = 12;
      int px = sx + sw - bw - 5;
      int py = sy + sh - bh - 5;
      dp_ui_draw_notched_box(fb, lay->w, lay->h, px + 1, py + 1, bw - 2, bh - 2, pill_bg, pill_bd, 1);
      dp_ui_blend_rect(fb, lay->w, lay->h, px + 3, py + 3, 6, 6, rgba_with_alpha(pal->ok, fg_a));
    }
  }
}

static void draw_system_tile(
  uint32_t *fb,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  const console_entry *sys,
  const slot_box *box,
  int hovered,
  int opacity
) {
  int cx = box->x;
  int cy = box->y;
  uint32_t border = rgba_with_alpha(hovered ? pal->sky : pal->line, (uint8_t)opacity);
  uint32_t fill = rgba_with_alpha(pal->paper, (uint8_t)opacity);
  dp_ui_draw_notched_box(fb, lay->w, lay->h, cx, cy, box->w, box->h, fill, border, 2);

  int sx = cx + box->bz;
  int sy = cy + box->bz;
  int sw = box->w - box->bz * 2;
  int sh = box->h - box->bz * 2;
  dp_ui_blend_rect(fb, lay->w, lay->h, sx, sy, sw, sh, rgba_with_alpha(pal->hollow, (uint8_t)opacity));

  int icon_sz = (sh * 78) / 100;
  int ix = sx + (sw - icon_sz) / 2;
  int iy = sy + (sh - icon_sz) / 2;
  if (strcmp(sys->id, "_start") == 0) {
    int psz = (sh * 44) / 100;
    if (psz < 24) psz = 24;
    dp_ui_draw_start_plus(fb, lay->w, lay->h, sx + (sw - psz) / 2, sy + (sh - psz) / 2, psz,
                          rgba_with_alpha(pal->blue, (uint8_t)opacity));
  } else if (!dp_ui_draw_system_icon_opacity(fb, lay->w, lay->h, ix, iy, icon_sz, sys->id, pal, opacity)) {
    int tw = dp_font_measure(DP_FONT_LG_BOLD, sys->name);
    dp_font_draw(fb, lay->w, lay->h, sx + (sw - tw) / 2, sy + (sh - dp_font_line_height(DP_FONT_LG_BOLD)) / 2,
                 DP_FONT_LG_BOLD, rgba_with_alpha(pal->blue, (uint8_t)opacity), sys->name);
  }
}

static void draw_corner_cursor(
  uint32_t *fb,
  int w,
  int h,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  dp_motion_pref motion,
  uint64_t anim_ms,
  uint32_t grab_ms,
  int dimmed
) {
  int gap = lay->cg;
  if (motion == DP_MOTION_FULL && ((anim_ms / 1000u) & 1u)) gap += 2;
  if (motion == DP_MOTION_FULL && grab_ms > 0u) {
    /* its corners pinch in by 0.035 of a card and spring back out past their place (grab()) */
    int k = js_round((double)lay->card_w * 0.035);
    if (k < 4) k = 4;
    double back = ease_bezier(0.25, 1.6, 0.5, 1.0, (double)(grab_ms - 1u) / (double)MOVE_GRAB_MS);
    gap -= js_round((double)k * (1.0 - back));
  }
  int cx0 = lay->center_x - gap;
  int cy0 = (lay->row_y - lay->rise - lay->card_h / 2) - gap;
  int cw = lay->card_w + gap * 2;
  int ch = lay->card_h + gap * 2;
  int arm = lay->ca;
  int th = 4;

  if (dimmed) {
    uint32_t c = rgba_with_alpha(pal->blue, 115u);
    dp_ui_blend_rect(fb, w, h, cx0, cy0, arm, th, c);
    dp_ui_blend_rect(fb, w, h, cx0, cy0 + th, th, arm - th, c);

    dp_ui_blend_rect(fb, w, h, cx0 + cw - arm, cy0, arm, th, c);
    dp_ui_blend_rect(fb, w, h, cx0 + cw - th, cy0 + th, th, arm - th, c);

    dp_ui_blend_rect(fb, w, h, cx0, cy0 + ch - th, arm, th, c);
    dp_ui_blend_rect(fb, w, h, cx0, cy0 + ch - arm, th, arm - th, c);

    dp_ui_blend_rect(fb, w, h, cx0 + cw - arm, cy0 + ch - th, arm, th, c);
    dp_ui_blend_rect(fb, w, h, cx0 + cw - th, cy0 + ch - arm, th, arm - th, c);
    return;
  }

  uint32_t c = pal->blue;
  dp_ui_fill_rect(fb, w, h, cx0, cy0, arm, th, c);
  dp_ui_fill_rect(fb, w, h, cx0, cy0, th, arm, c);

  dp_ui_fill_rect(fb, w, h, cx0 + cw - arm, cy0, arm, th, c);
  dp_ui_fill_rect(fb, w, h, cx0 + cw - th, cy0, th, arm, c);

  dp_ui_fill_rect(fb, w, h, cx0, cy0 + ch - th, arm, th, c);
  dp_ui_fill_rect(fb, w, h, cx0, cy0 + ch - arm, th, arm, c);

  dp_ui_fill_rect(fb, w, h, cx0 + cw - arm, cy0 + ch - th, arm, th, c);
  dp_ui_fill_rect(fb, w, h, cx0 + cw - th, cy0 + ch - arm, th, arm, c);
}


static const char *const TAB_NAMES[2] = { "Dreamports", "Make" };

/* `a` turned `t` of the way to `b`, colour by colour */
static uint32_t mix_rgba(uint32_t a, uint32_t b, double t) {
  if (t <= 0.0) return a;
  if (t >= 1.0) return b;
  uint32_t out = 0u;
  for (int sh = 0; sh < 32; sh += 8) {
    double ca = (double)((a >> sh) & 0xFFu), cb = (double)((b >> sh) & 0xFFu);
    out |= ((uint32_t)(ca + (cb - ca) * t + 0.5) & 0xFFu) << sh;
  }
  return out;
}

/* a tab's word in the middle of `cx`, fading letter by letter toward the ring's outer edge and gone past it (.tabs'
   mask) */
static void draw_tab_word(uint32_t *fb, const catalog_layout *lay, int cx, int ty, int th, const char *word,
                          dp_font_style fst, uint32_t ink) {
  int ring_l = lay->w / 2 - lay->tabs_w / 2;
  int ring_r = ring_l + lay->tabs_w;
  int gx = cx - dp_font_measure(fst, word) / 2;
  int gy = ty + (th - dp_font_line_height(fst)) / 2;
  uint32_t ink_a = (ink >> 24) & 0xFFu;
  for (const char *c = word; *c; c++) {
    char one[2] = { *c, '\0' };
    int gw = dp_font_measure(fst, one);
    int mid = gx + gw / 2;
    int in = (mid - ring_l) < (ring_r - mid) ? (mid - ring_l) : (ring_r - mid);
    if (in > 0) {
      int alpha = (lay->tabs_fade > 0 && in < lay->tabs_fade) ? (255 * in) / lay->tabs_fade : 255;
      alpha = alpha * (int)ink_a / 255;
      if (alpha > 0) dp_font_draw(fb, lay->w, lay->h, gx, gy, fst, rgba_with_alpha(ink | 0xFF000000u, (uint8_t)alpha), one);
    }
    gx += gw;
  }
}

static void render_topbar(
  const dp_catalog_ui *ui,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb,
  int search_matches
) {
  int mark_sz = DP_TOK_BAR_MARK_PX;
  dp_mark_draw(fb, lay->w, lay->h, DP_TOK_BAR_MARK_X, (lay->top_h - mark_sz) / 2, mark_sz,
               ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);

  if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
    /* a game's page shows no tabs */
  } else if (ui->search_active) {
    int typing = !ui->search_in_results;
    dp_ui_draw_notched_box(fb, lay->w, lay->h, lay->search_x, lay->search_y,
                           lay->search_w, lay->search_h, pal->paper,
                           typing ? pal->blue : pal->line, DP_TOK_FRAME_PX);
    if (typing) {
      dp_ui_draw_outline(fb, lay->w, lay->h, lay->search_x, lay->search_y,
                         lay->search_w, lay->search_h,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
    }
    /* .search: 10px, a 13px glass, 8px, then the words at 13.5px */
    dp_ui_draw_pixel_icon_fit(fb, lay->w, lay->h, lay->search_x + 2 + 10,
                              lay->search_y + (lay->search_h - 13) / 2, 13, 13, DP_ICON_SEARCH,
                              typing ? pal->blue : pal->dim);

    char qbuf[96];
    int has_q = ui->search_query[0] != '\0';
    int blink = typing && ((ui->motion == DP_MOTION_CALM) || (((ui->anim_ms / 500u) & 1u) == 0u));
    int ty = lay->search_y + (lay->search_h - dp_font_line_height(DP_FONT_13_5)) / 2;
    int qx = lay->search_x + 2 + 10 + 13 + 8;
    int right_edge = (lay->osk_btn_w > 0) ? lay->osk_btn_x : lay->search_end_x;
    int max_qw = right_edge - qx - 8;
    if (has_q && search_matches >= 0) {
      char cnt[32];
      snprintf(cnt, sizeof cnt, "%d %s", search_matches, search_matches == 1 ? "result" : "results");
      int cw = dp_font_measure(DP_FONT_11_5, cnt);
      if (max_qw >= cw + 56) {
        int cy = lay->search_y + dp_font_line_top(DP_FONT_11_5, lay->search_h);
        dp_font_draw(fb, lay->w, lay->h, right_edge - 8 - cw, cy, DP_FONT_11_5, pal->dim, cnt);
        max_qw -= cw + 14;
      }
    }
    if (has_q) {
      snprintf(qbuf, sizeof qbuf, "%s%s", ui->search_query, blink ? "|" : "");
      dp_font_draw_clipped(fb, lay->w, lay->h, qx, ty, max_qw, DP_FONT_13_5, pal->ink, qbuf);
    } else {
      snprintf(qbuf, sizeof qbuf, "Search %s", ui->tab_idx == 1 ? "Make" : "Dreamports");
      if (blink) {
        dp_font_draw(fb, lay->w, lay->h, qx - 2, ty, DP_FONT_13_5, pal->ink, "|");
      }
      int ph_off = typing ? 4 : 0;
      dp_font_draw_clipped(fb, lay->w, lay->h, qx + ph_off, ty,
                           max_qw > ph_off ? max_qw - ph_off : 0, DP_FONT_13_5, pal->dim, qbuf);
    }

    if (lay->osk_btn_w > 0) {
      int osk_hov = point_in_box(ui->hover_x, ui->hover_y, lay->osk_btn_x, lay->osk_btn_y,
                                 lay->osk_btn_w, lay->osk_btn_h);
      if (ui->osk.open) {
        dp_ui_fill_rect(fb, lay->w, lay->h, lay->osk_btn_x, lay->osk_btn_y,
                        lay->osk_btn_w, lay->osk_btn_h, pal->sky);
      } else if (osk_hov) {
        dp_ui_fill_rect(fb, lay->w, lay->h, lay->osk_btn_x, lay->osk_btn_y,
                        lay->osk_btn_w, lay->osk_btn_h, pal->hover);
      }
      int kbd_ico = dp_ui_px_icon_find("keyboard");
      uint32_t kbd_col = ui->osk.open ? DP_TOK_ON_SKY : (osk_hov ? pal->ink : pal->dim);
      if (kbd_ico >= 0) {
        dp_ui_draw_px_icon(fb, lay->w, lay->h, lay->osk_btn_x + (lay->osk_btn_w - 16) / 2,
                           lay->osk_btn_y + (lay->osk_btn_h - 16) / 2, 16, kbd_ico, kbd_col);
      }
    }

    int end_hov = point_in_box(ui->hover_x, ui->hover_y, lay->search_end_x, lay->search_end_y,
                               lay->search_end_w, lay->search_end_h);
    if (end_hov) {
      dp_ui_fill_rect(fb, lay->w, lay->h, lay->search_end_x, lay->search_end_y,
                      lay->search_end_w, lay->search_end_h, pal->hover);
    }
    int ex = lay->search_end_x + 6;
    int hw = dp_ui_draw_hint(fb, lay->w, lay->h, ex, lay->search_end_y, lay->search_end_h,
                             DP_HINT_BACK, ui->input_mode, pal, 0);
    if (hw > 0) ex += hw + 6;
    dp_ui_draw_pixel_icon_fit(fb, lay->w, lay->h, ex,
                              lay->search_end_y + (lay->search_end_h - 11) / 2, 11, 11, DP_ICON_CLOSE,
                              end_hov ? pal->ink : pal->dim);
  } else {
    if (lay->shoulders) {
      /* each goes down 2 px as it is pressed, by a click or as its key turns the ring, in 0.1 s (.shoulder) */
      int l_dy = js_round(2.0 * turn_level(&ui->shoulder[0], ui->shoulder[0].aim, ease_css));
      int r_dy = js_round(2.0 * turn_level(&ui->shoulder[1], ui->shoulder[1].aim, ease_css));
      int l_hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_l_x, lay->btn_l_y, lay->btn_l_w, lay->btn_l_h);
      int r_hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_r_x, lay->btn_r_y, lay->btn_r_w, lay->btn_r_h);
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        dp_ui_draw_pad_chip_raw(fb, lay->w, lay->h, lay->btn_l_x, lay->btn_l_y + l_dy, "LB",
                                l_hov ? pal->blue : 0u, pal);
        dp_ui_draw_pad_chip_raw(fb, lay->w, lay->h, lay->btn_r_x, lay->btn_r_y + r_dy, "RB",
                                r_hov ? pal->blue : 0u, pal);
      } else {
        /* their letters are 12 px bold on a line as high, and 11 px on a narrow window, where the line stands 4.5 px
           down the box and the browser puts its letters on the whole pixel under (.shoulder) */
        dp_font_style sh_face = lay->tabs_small ? DP_FONT_11_BOLD_SHOULDER : DP_FONT_12_BOLD;
        int sh_line = lay->tabs_small ? 11 : 12;
        dp_ui_draw_notched_box(fb, lay->w, lay->h, lay->btn_l_x + 2, lay->btn_l_y + 2 + l_dy,
                               lay->btn_l_w - 4, lay->btn_l_h - 4,
                               l_hov ? pal->sky : pal->chip,
                               l_hov ? pal->sky : pal->chip, 2);
        int lw = dp_font_measure(sh_face, "L");
        dp_font_draw(fb, lay->w, lay->h, lay->btn_l_x + (lay->btn_l_w - lw) / 2,
                     lay->btn_l_y + l_dy + js_round((lay->btn_l_h - sh_line) / 2.0) + dp_font_line_top(sh_face, sh_line),
                     sh_face, l_hov ? DP_TOK_ON_SKY : pal->on_chip, "L");

        dp_ui_draw_notched_box(fb, lay->w, lay->h, lay->btn_r_x + 2, lay->btn_r_y + 2 + r_dy,
                               lay->btn_r_w - 4, lay->btn_r_h - 4,
                               r_hov ? pal->sky : pal->chip,
                               r_hov ? pal->sky : pal->chip, 2);
        int rw = dp_font_measure(sh_face, "R");
        dp_font_draw(fb, lay->w, lay->h, lay->btn_r_x + (lay->btn_r_w - rw) / 2,
                     lay->btn_r_y + r_dy + js_round((lay->btn_r_h - sh_line) / 2.0) + dp_font_line_top(sh_face, sh_line),
                     sh_face, r_hov ? DP_TOK_ON_SKY : pal->on_chip, "R");
      }
    }

    int tx[2] = { lay->tab0_x, lay->tab1_x };
    int tw_arr[2] = { lay->tab0_w, lay->tab1_w };
    int ty_arr[2] = { lay->tab0_y, lay->tab1_y };
    int th_arr[2] = { lay->tab0_h, lay->tab1_h };

    /* a turn that wraps round: each tab goes on out of sight from where it was, fading over 260 ms, while it comes back
       in at the other edge (tabGoesOn()) */
    double turned = ui->tab_dir != 0.0f ? 1.0 - (double)ui->tab_anim_offset / (double)ui->tab_dir : 1.0;
    if (ui->tab_anim_offset != 0.0f && ui->tab_ms < DP_TOK_MS_TAB_GONE &&
        ui->tab_from != ui->tab_idx - (int)ui->tab_dir) {
      int gone_a = (int)(255.0 * (1.0 - ease_css((double)ui->tab_ms / (double)DP_TOK_MS_TAB_GONE)) + 0.5);
      for (int t = 0; t < 2; t++) {
        double at = (double)(t - ui->tab_from) - (double)ui->tab_dir * turned;
        int cx_g = lay->w / 2 + (int)floor(at * (double)lay->tabs_step + 0.5);
        draw_tab_word(fb, lay, cx_g, ty_arr[t], th_arr[t], TAB_NAMES[t], lay->tabs_small ? DP_FONT_SM : DP_FONT_13_5,
                      rgba_with_alpha(pal->dim, (uint8_t)gone_a));
      }
    }
    for (int t = 0; t < 2; t++) {
      int sel = (ui->tab_idx == t);
      dp_font_style fst = lay->tabs_small ? (sel ? DP_FONT_12_BOLD : DP_FONT_SM) : (sel ? DP_FONT_13_5_BOLD : DP_FONT_13_5);
      int hov = point_in_box(ui->hover_x, ui->hover_y, tx[t], ty_arr[t], tw_arr[t], th_arr[t]);
      /* its colour fades to ink as it is chosen or pointed at, and back, in 0.2 s (.tab) */
      double lit = ui->tab_ink[t].ready ? turn_level(&ui->tab_ink[t], ui->tab_ink[t].aim, ease_css) : ((sel || hov) ? 1.0 : 0.0);
      draw_tab_word(fb, lay, tx[t] + tw_arr[t] / 2, ty_arr[t], th_arr[t], TAB_NAMES[t], fst, mix_rgba(pal->dim, pal->ink, lit));
    }

    /* the mark under the chosen tab takes the new one's width as the ring turns (.tabs.is-turning .tab-mark) */
    int mark_w = js_round((double)strlen(TAB_NAMES[ui->tab_idx]) * lay->tabs_ch) + 14;
    if (ui->tab_anim_offset != 0.0f && ui->tab_from != ui->tab_idx) {
      int from_w = js_round((double)strlen(TAB_NAMES[ui->tab_from ? 1 : 0]) * lay->tabs_ch) + 14;
      mark_w = from_w + js_round((double)(mark_w - from_w) * turned);
    }
    dp_ui_fill_rect(fb, lay->w, lay->h, lay->w / 2 - mark_w / 2, lay->tabs_y + lay->tabs_h - 11, mark_w, 4, pal->sky);
  }

  /* Right status: optional connected gamepad + [M/RS speaker] menu sounds toggle */
  dp_ui_status_box st = { lay->btn_sound_x, lay->btn_sound_y, lay->btn_sound_w, lay->btn_sound_h,
                          lay->sound_key, lay->pad_x, lay->pad_w };
  int st_hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_sound_x, lay->btn_sound_y,
                            lay->btn_sound_w, lay->btn_sound_h);
  if (st_hov && ui->mouse_down) st.y += 2;
  dp_ui_draw_status_for(fb, lay->w, lay->h, &st, lay->top_h, ui->sound_on, st_hov, ui->input_mode, pal);
}

/* a system's name and icon over its row (.sys-head), at `opacity` of 255 */
static void draw_row_head(uint32_t *fb, const catalog_layout *lay, const dp_theme_palette *pal, const char *cid,
                          const char *name, int opacity) {
  if (opacity <= 0) return;
  int W = lay->w, H = lay->h;
  int tw = dp_font_measure(DP_FONT_14_BOLD, name);
  int icon_sz = 22;
  int has_ico = dp_ui_has_system_icon(cid);
  int total_w = (has_ico ? icon_sz + 8 : 0) + tw;
  int hx = (W - total_w) / 2;
  int cur_top = lay->row_y - lay->rise - lay->card_h / 2 - lay->cg;
  int hy = cur_top - 8 - icon_sz;
  /* Avoid overlapping the Shelf/View Strip on ultra-short windows (e.g. 640x400, 320x320) */
  if (lay->shelf_show && hy < lay->shelf_y + lay->shelf_h + 2) return;
  /* Soft translucent backing scrim in pal->page so unboxed headers stay legible over drifting labels */
  {
    int outer_a = (72 * opacity) / 255;
    int inner_a = (152 * opacity) / 255;
    if (outer_a > 0) {
      dp_ui_blend_rect(fb, W, H, hx - 16, hy - 5, total_w + 32, icon_sz + 10,
                       rgba_with_alpha(pal->page, (uint8_t)outer_a));
    }
    if (inner_a > 0) {
      dp_ui_blend_rect(fb, W, H, hx - 10, hy - 2, total_w + 20, icon_sz + 4,
                       rgba_with_alpha(pal->page, (uint8_t)inner_a));
    }
  }
  if (has_ico) {
    if (opacity >= 255) dp_ui_draw_system_icon(fb, W, H, hx, hy, icon_sz, cid, pal);
    else dp_ui_draw_system_icon_opacity(fb, W, H, hx, hy, icon_sz, cid, pal, opacity);
    hx += icon_sz + 8;
  }
  dp_font_draw(fb, W, H, hx, hy + (icon_sz - dp_font_line_height(DP_FONT_14_BOLD)) / 2, DP_FONT_14_BOLD,
               opacity >= 255 ? pal->ink : rgba_with_alpha(pal->ink, (uint8_t)opacity), name);
}

static void draw_row_view_icon(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
  /* 14x10 crisp 3-card carousel glyph */
  dp_ui_fill_rect(fb, W, H, x + 0, y + 2, 3, 6, col);
  dp_ui_fill_rect(fb, W, H, x + 4, y + 0, 6, 10, col);
  dp_ui_fill_rect(fb, W, H, x + 11, y + 2, 3, 6, col);
}

static void draw_grid_view_icon(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
  /* 12x10 crisp 2x2 grid glyph */
  dp_ui_fill_rect(fb, W, H, x + 0, y + 0, 5, 4, col);
  dp_ui_fill_rect(fb, W, H, x + 7, y + 0, 5, 4, col);
  dp_ui_fill_rect(fb, W, H, x + 0, y + 6, 5, 4, col);
  dp_ui_fill_rect(fb, W, H, x + 7, y + 6, 5, 4, col);
}

static void render_shelf_strip(
  const dp_catalog_ui *ui,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  if (!ui || !lay || !pal || !fb || !lay->shelf_show) return;
  int W = lay->w, H = lay->h;
  int sy = lay->shelf_y;
  int sh = lay->shelf_h;
  int hit_y0 = sy - 3;
  int hit_h = sh + 6; /* 40px touch hit target */
  int hx = ui->quit_confirm_open ? -10000 : ui->hover_x;
  int hy = ui->quit_confirm_open ? -10000 : ui->hover_y;

  /* 1. Left/Center Shelf Segmented Control */
  const char *lbls[4];
  int active_seg = 0;
  int hover_seg = -1;
  int focus_seg = -1;
  int pressed_seg = -1;
  int cur_x = lay->shelf_seg_x + DP_TOK_FRAME_PX;
  for (int i = 0; i < lay->shelf_seg_count; i++) {
    lbls[i] = lay->shelf_labels[i];
    if (lay->shelf_ids[i] == ui->shelf) active_seg = i;
    int sw = lay->shelf_seg_widths[i];
    if (point_in_box(hx, hy, cur_x, hit_y0, sw, hit_h)) {
      hover_seg = i;
      if (ui->mouse_down) pressed_seg = i;
    }
    cur_x += sw;
  }
  if (ui->shelf_focused && ui->keyed && ui->shelf_focus_idx >= 0 && ui->shelf_focus_idx < lay->shelf_seg_count) {
    focus_seg = ui->shelf_focus_idx;
  }
  dp_font_style sh_font = lay->shelf_compact_font ? DP_FONT_11 : DP_FONT_12_5;
  dp_ui_draw_seg_ex(fb, W, H, lay->shelf_seg_x, sy, lay->shelf_seg_w, sh,
                    lbls, lay->shelf_seg_widths, lay->shelf_seg_count,
                    active_seg, hover_seg, focus_seg, pressed_seg, -1, sh_font, pal);

  if (!lay->shelf_has_right) return;

  /* 2. Right Sort Cycle Button */
  int sort_hov = point_in_box(hx, hy, lay->btn_sort_x, hit_y0, lay->btn_sort_w, hit_h);
  int sort_dy = (sort_hov && ui->mouse_down) ? 1 : 0;
  dp_ui_draw_notched_outer(fb, W, H, lay->btn_sort_x, sy + sort_dy, lay->btn_sort_w, sh,
                           sort_hov ? pal->hover : pal->paper,
                           sort_hov ? pal->sky : pal->line);
  dp_font_style sfont = (W < 480) ? DP_FONT_11 : DP_FONT_12_5;
  int stw = dp_font_measure(sfont, lay->sort_label);
  int stx = lay->btn_sort_x + (lay->btn_sort_w - stw) / 2;
  int sty = sy + sort_dy + dp_font_line_top(sfont, sh);
  if (stw <= lay->btn_sort_w - 8) {
    dp_font_draw(fb, W, H, stx, sty, sfont, sort_hov ? pal->ink : pal->dim, lay->sort_label);
  } else {
    dp_font_draw_clipped(fb, W, H, lay->btn_sort_x + 4, sty, lay->btn_sort_w - 8,
                         sfont, sort_hov ? pal->ink : pal->dim, lay->sort_label);
  }
  if (ui->shelf_focused && ui->keyed && ui->shelf_focus_idx == lay->shelf_seg_count) {
    dp_ui_draw_outline(fb, W, H, lay->btn_sort_x, sy + sort_dy, lay->btn_sort_w, sh,
                       DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
  }

  /* 3. Right Row | Grid 2-Segment Toggle */
  int vx = lay->btn_view_x;
  int vw = lay->btn_view_w;
  int iw = vw - 4;
  int ih = sh - 4;
  int c0_w = (iw - 2) / 2;
  int c1_w = (iw - 2) - c0_w;
  int c0_x = vx + 2;
  int c1_x = c0_x + c0_w + 2;
  int view_hov0 = point_in_box(hx, hy, vx, hit_y0, c0_w + 2, hit_h);
  int view_hov1 = point_in_box(hx, hy, c1_x, hit_y0, c1_w + 2, hit_h);
  int act_grid = ui->grid_mode ? 1 : 0;

  dp_ui_draw_notched_outer(fb, W, H, vx, sy, vw, sh, pal->paper, pal->line);
  dp_ui_draw_line_v(fb, W, H, c0_x + c0_w, sy + 2, ih, 2, pal->line);

  /* Segment 0: Row */
  uint32_t bg0 = (!act_grid) ? pal->sky : (view_hov0 ? pal->hover : 0u);
  uint32_t fg0 = (!act_grid) ? DP_TOK_ON_SKY : (view_hov0 ? pal->ink : pal->dim);
  if (bg0) dp_ui_blend_rect(fb, W, H, c0_x, sy + 2, c0_w, ih, bg0);
  if (lay->view_icon_only) {
    draw_row_view_icon(fb, W, H, c0_x + (c0_w - 14) / 2, sy + 2 + (ih - 10) / 2, fg0);
  } else {
    int tw = dp_font_measure(DP_FONT_12_5, "Row");
    int tot = 14 + 5 + tw;
    int rx = c0_x + (c0_w - tot) / 2;
    draw_row_view_icon(fb, W, H, rx, sy + 2 + (ih - 10) / 2, fg0);
    dp_font_draw(fb, W, H, rx + 19, sy + 2 + dp_font_line_top(DP_FONT_12_5, ih), DP_FONT_12_5, fg0, "Row");
  }

  /* Segment 1: Grid */
  uint32_t bg1 = (act_grid) ? pal->sky : (view_hov1 ? pal->hover : 0u);
  uint32_t fg1 = (act_grid) ? DP_TOK_ON_SKY : (view_hov1 ? pal->ink : pal->dim);
  if (bg1) dp_ui_blend_rect(fb, W, H, c1_x, sy + 2, c1_w, ih, bg1);
  if (lay->view_icon_only) {
    draw_grid_view_icon(fb, W, H, c1_x + (c1_w - 12) / 2, sy + 2 + (ih - 10) / 2, fg1);
  } else {
    int tw = dp_font_measure(DP_FONT_12_5, "Grid");
    int tot = 12 + 5 + tw;
    int gx = c1_x + (c1_w - tot) / 2;
    draw_grid_view_icon(fb, W, H, gx, sy + 2 + (ih - 10) / 2, fg1);
    dp_font_draw(fb, W, H, gx + 17, sy + 2 + dp_font_line_top(DP_FONT_12_5, ih), DP_FONT_12_5, fg1, "Grid");
  }

  if (ui->shelf_focused && ui->keyed && ui->shelf_focus_idx == lay->shelf_seg_count + 1) {
    dp_ui_draw_outline(fb, W, H, vx, sy, vw, sh,
                       DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->blue);
  }
}

/* ---------- Responsive Multi-Column Grid View (2..5 columns, 8:5 art, max 2 badges, 36px footer) ---------- */

typedef struct grid_layout {
  int band_y0, band_y1, band_h;
  int cols;
  int gutter;
  int pad_top, pad_bot;
  int card_w, art_h, foot_h, card_h;
  int x0;
  int rows;
  int content_h;
  int max_scroll;
  int scroll;
  double scroll_vis;
} grid_layout;

static void compute_grid_layout(
  const dp_catalog_ui *ui,
  const catalog_layout *lay,
  int vis_count,
  grid_layout *gl
) {
  memset(gl, 0, sizeof *gl);
  int W = lay->w, H = lay->h;
  int osk_reserve = ui->osk.open ? (dp_osk_ui_height(W, H) + 6) : 0;
  gl->band_y0 = ui->search_active ? (lay->top_h + 10) : (lay->top_h + (H < 500 ? 46 : 52));
  gl->band_y1 = H - lay->bot_h - 8 - osk_reserve;
  if (gl->band_y1 < gl->band_y0 + 80) gl->band_y1 = gl->band_y0 + 80;
  gl->band_h = gl->band_y1 - gl->band_y0;

  int pad_x = (W < 640) ? 16 : 24;
  gl->gutter = 16;
  gl->pad_top = 8;
  gl->pad_bot = 8;
  if (W < 640) gl->cols = 2;
  else if (W < 960) gl->cols = 3;
  else if (W < 1400) gl->cols = 4;
  else gl->cols = 5;

  int inner_w = W - pad_x * 2;
  int cw = (inner_w - gl->gutter * (gl->cols - 1)) / gl->cols;
  if (cw > 320) cw = 320;
  if (cw < 140 && inner_w >= 140 * gl->cols + gl->gutter * (gl->cols - 1)) cw = 140;
  if (cw < 96) cw = 96;
  gl->card_w = cw;
  gl->art_h = ((cw - 4) * 5) / 8;
  if (gl->art_h < 56) gl->art_h = 56;
  gl->foot_h = 36;
  gl->card_h = 2 + gl->art_h + 1 + gl->foot_h + 2;

  int tot_w = gl->cols * gl->card_w + (gl->cols - 1) * gl->gutter;
  gl->x0 = (W - tot_w) / 2;
  gl->rows = (vis_count > 0) ? ((vis_count + gl->cols - 1) / gl->cols) : 0;
  gl->content_h = gl->pad_top + (gl->rows > 0 ? (gl->rows * gl->card_h + (gl->rows - 1) * gl->gutter) : 0) + gl->pad_bot;
  gl->max_scroll = (gl->content_h > gl->band_h) ? (gl->content_h - gl->band_h) : 0;
  gl->scroll = ui->grid_scroll < 0 ? 0 : (ui->grid_scroll > gl->max_scroll ? gl->max_scroll : ui->grid_scroll);
  if (ui->motion == DP_MOTION_CALM) {
    gl->scroll_vis = (double)gl->scroll;
  } else {
    double v = ui->grid_scroll_vis;
    if (v < 0.0) v = 0.0;
    if (v > (double)gl->max_scroll) v = (double)gl->max_scroll;
    gl->scroll_vis = v;
  }
}

static void grid_card_rect(const grid_layout *gl, int vi, int *ox, int *oy, int *ow, int *oh) {
  int col = vi % gl->cols;
  int row = vi / gl->cols;
  *ox = gl->x0 + col * (gl->card_w + gl->gutter);
  *oy = gl->pad_top + row * (gl->card_h + gl->gutter) - js_round(gl->scroll_vis);
  *ow = gl->card_w;
  *oh = gl->card_h;
}

static void grid_ensure_visible(dp_catalog_ui *ui, const catalog_layout *lay, int vis_count, int vpos) {
  if (!ui || vis_count <= 0 || vpos < 0 || vpos >= vis_count) return;
  grid_layout gl;
  compute_grid_layout(ui, lay, vis_count, &gl);
  int row = vpos / gl.cols;
  int top = gl.pad_top + row * (gl.card_h + gl.gutter);
  int bot = top + gl.card_h;
  const int pad = DP_TOK_FOCUS_OFFSET + DP_TOK_FOCUS_THICK + 2;
  int scroll = gl.scroll;
  if (top - scroll < pad) scroll = top - pad;
  else if (bot - scroll > gl.band_h - pad) scroll = bot - (gl.band_h - pad);
  if (scroll < 0) scroll = 0;
  if (scroll > gl.max_scroll) scroll = gl.max_scroll;
  if (scroll != ui->grid_scroll) {
    ui->grid_scroll = scroll;
    ui->grid_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
    if (ui->motion == DP_MOTION_CALM) ui->grid_scroll_vis = (double)scroll;
  }
}

static void render_grid_view(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb,
  const int *vis,
  int vis_count,
  int vpos,
  int dim_cursor
) {
  int W = lay->w, H = lay->h;
  grid_layout gl;
  compute_grid_layout(ui, lay, vis_count, &gl);
  ui->grid_cols = gl.cols;
  ui->grid_scroll = gl.scroll;
  if (ui->grid_scroll_vis > (double)gl.max_scroll) ui->grid_scroll_vis = (double)gl.max_scroll;
  if (ui->grid_scroll_vis < 0.0) ui->grid_scroll_vis = 0.0;

  if (gl.band_y0 < 0 || gl.band_y1 > H || gl.band_h <= 0) return;

  int ft = (gl.scroll_vis > 0.5) ? 14 : 0;
  int fbm = (gl.max_scroll > 0 && gl.scroll_vis < (double)gl.max_scroll - 0.5) ? 18 : 0;
  if (ft > 0 || fbm > 0) {
    dp_ui_fade_capture(&ui->ins_fade_buf, fb, W, H, 0, gl.band_y0, W, gl.band_h, ft, fbm);
  }

  uint32_t *cb = fb + (size_t)gl.band_y0 * (size_t)W;
  int CH = gl.band_h;
  int in_band = (!ui->drag_moved && !ui->quit_confirm_open && !ui->osk.open &&
                 ui->hover_x >= 0 && ui->hover_y >= gl.band_y0 && ui->hover_y < gl.band_y1);
  int hx = in_band ? ui->hover_x : -10000;
  int hy = in_band ? (ui->hover_y - gl.band_y0) : -10000;

  int fx = 0, fy = 0, fw = 0, fh = 0, draw_focus = 0;

  for (int vi = 0; vi < vis_count; vi++) {
    int cx, cy, cw, ch;
    grid_card_rect(&gl, vi, &cx, &cy, &cw, &ch);
    if (cy + ch < -8 || cy > CH + 8) continue;

    const dp_catalog_game *g = &cat->games[vis[vi]];
    const dp_catalog_game_meta *meta = find_game_meta(ui, g);
    int is_sel = (vi == vpos);
    int is_foc = (!ui->shelf_focused && !dim_cursor && is_sel);
    int is_hov = point_in_box(hx, hy, cx, cy, cw, ch);
    int dy = (is_hov && ui->mouse_down) ? 2 : 0;

    uint32_t bd = is_hov ? pal->sky : (is_foc ? pal->blue : pal->line);
    dp_ui_draw_notched_outer(cb, W, CH, cx, cy + dy, cw, ch, pal->paper, bd);

    int ax = cx + 2;
    int ay = cy + dy + 2;
    int aw = cw - 4;
    int ah = gl.art_h;

    if (g->preview.frame_count > 0u) {
      uint32_t fi = 0u;
      if (is_foc && ui->motion == DP_MOTION_FULL && g->preview.frame_count > 1u) {
        uint32_t d = g->preview.frame_delay_ms ? g->preview.frame_delay_ms : 110u;
        fi = (uint32_t)((ui->anim_ms / (uint64_t)d) % (uint64_t)g->preview.frame_count);
      }
      blit_thumb_opacity(ui, cb, W, CH, ax, ay, aw, ah, &g->preview.frames[fi], 255);
    } else {
      draw_emblem_screen(cb, W, CH, ax, ay, aw, ah, 255);
    }
    if (is_foc) {
      draw_clips(ui, cb, W, CH, vis[vi], 0, ax, ay, aw, ah, 255, 0);
    }

    /* Max 2 quiet top-right corner badges (6px inset, 20x20 notched micro-pills) */
    if (aw >= 72 && ah >= 40) {
      int bx = ax + aw - 6 - 20;
      int by = ay + 6;
      uint32_t pbg = rgba_with_alpha(pal->paper, 232u);

      /* Badge 2 (status, at most 1): Mastered gold trophy -> Ready ok dot -> Needs copy lock */
      dp_ui_draw_notched_box(cb, W, CH, bx + 1, by + 1, 18, 18, pbg, pal->line, 1);
      if (g->achievement_status == DP_GAME_STATUS_MASTERED ||
          (g->achievement_count > 0u && g->achievements_earned >= g->achievement_count)) {
        dp_ui_draw_trophy(cb, W, CH, bx + 4, by + 5, 1, 1);
      } else if (g->copies_ready) {
        dp_ui_fill_rect(cb, W, CH, bx + 7, by + 7, 6, 6, pal->ok);
      } else {
        dp_ui_draw_pixel_icon(cb, W, CH, bx + 6, by + 6, 1, DP_ICON_LOCK, pal->dim);
      }
      bx -= 24;

      /* Badge 1 (favorite star, only if favorited) */
      if (meta && meta->favorite && bx >= ax + 6) {
        dp_ui_draw_notched_box(cb, W, CH, bx + 1, by + 1, 18, 18, pbg, pal->line, 1);
        dp_ui_draw_star(cb, W, CH, bx + 4, by + 3, 12, 13, 255);
      }
    }

    /* 1px hairline + 36px integrated caption footer */
    int line_y = ay + ah;
    dp_ui_fill_rect(cb, W, CH, ax, line_y, aw, 1, pal->line);
    int foot_y = line_y + 1;
    if (is_hov) dp_ui_fill_rect(cb, W, CH, ax, foot_y, aw, gl.foot_h, pal->hover);

    int tx = ax + 8;
    int tw = aw - 16;
    if (tw > 8) {
      dp_font_draw_clipped(cb, W, CH, tx, foot_y + 2 + dp_font_line_top(DP_FONT_12_5, 16),
                           tw, DP_FONT_12_5, pal->ink, g->title);
      char sub[96];
      char dur[24];
      dur[0] = '\0';
      if (meta && meta->play_time_sec > 0u) format_play_duration(meta->play_time_sec, dur, sizeof dur);
      const char *plat = g->platform[0] ? g->platform : canonical_console_name(g->console_id, "");
      if (dur[0] && aw >= 188) {
        snprintf(sub, sizeof sub, "%.48s \xC2\xB7 %s", plat, dur);
      } else if (dur[0]) {
        snprintf(sub, sizeof sub, "%s", dur);
      } else {
        snprintf(sub, sizeof sub, "%.64s", plat);
      }
      dp_font_draw_clipped(cb, W, CH, tx, foot_y + 19 + dp_font_line_top(DP_FONT_11, 14),
                           tw, DP_FONT_11, pal->dim, sub);
    }

    if (is_sel) {
      ui->card_rect_x = cx;
      ui->card_rect_y = gl.band_y0 + cy;
      ui->card_rect_w = cw;
      ui->card_rect_h = ch;
      if (is_foc && ui->keyed) {
        fx = cx;
        fy = cy + dy;
        fw = cw;
        fh = ch;
        draw_focus = 1;
      }
    }
  }

  if (draw_focus) {
    dp_ui_draw_outline(cb, W, CH, fx, fy, fw, fh, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
  }

  if (ft > 0 || fbm > 0) {
    dp_ui_fade_apply(&ui->ins_fade_buf, fb, W, H, 0, gl.band_y0, W, gl.band_h, ft, fbm);
  }

  if (gl.max_scroll > 0 && ui->grid_scroll_thumb_ms > 0u) {
    double fade = (ui->motion == DP_MOTION_CALM || ui->grid_scroll_thumb_ms >= 250u)
      ? 1.0 : ((double)ui->grid_scroll_thumb_ms / 250.0);
    int alpha = js_round(135.0 * fade);
    if (alpha > 0 && gl.band_h >= 28) {
      int track_y0 = gl.band_y0 + 6;
      int track_h = gl.band_h - 12;
      int thumb_h = js_round((double)track_h * ((double)gl.band_h / (double)gl.content_h));
      if (thumb_h < 24) thumb_h = 24;
      if (thumb_h > track_h) thumb_h = track_h;
      double ratio = (double)gl.scroll_vis / (double)gl.max_scroll;
      if (ratio < 0.0) ratio = 0.0;
      if (ratio > 1.0) ratio = 1.0;
      int thumb_y = track_y0 + js_round((double)(track_h - thumb_h) * ratio);
      dp_ui_blend_rect(fb, W, H, W - 6, thumb_y, 4, thumb_h, rgba_with_alpha(pal->dim, (uint8_t)alpha));
    }
  }
}

/* ---------- Centered Contextual Footer Action Bar (hidden <760px or on Touch) ---------- */

typedef struct footer_hint_pair {
  const char *key_label;
  const char *pad_label;
  int pad_icon;
  int is_arrows;
  const char *text;
} footer_hint_pair;

static int footer_chip_width(const footer_hint_pair *p, dp_ui_input_mode mode) {
  if (mode == DP_UI_INPUT_PAD) {
    if (p->pad_icon >= 0) return 24;
    if (p->pad_label && p->pad_label[0]) return dp_ui_pad_chip_width(p->pad_label);
    return 0;
  }
  if (p->is_arrows) return dp_ui_arrow_keycap_width();
  if (p->key_label && p->key_label[0]) return dp_ui_key_width(p->key_label);
  return 0;
}

static int corner_inside_shift(const dp_catalog_ui *ui, const catalog_layout *lay);

static void render_contextual_footer(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb,
  int at_sys,
  const int *vis,
  int vis_count,
  int note_in_bot_bar
) {
  if (!ui || !lay || !pal || !fb) return;
  if (ui->pane != DP_CATALOG_VIEW_ROW || lay->w < 760 || ui->input_mode == DP_UI_INPUT_TOUCH || note_in_bot_bar) {
    return;
  }
  int shift = corner_inside_shift(ui, lay);
  int left_end = lay->btn_about_x + shift + lay->btn_about_w + 16;
  int right_start = lay->btn_get_x - 16;
  int span_w = right_start - left_end;
  if (span_w < 240) return;

  footer_hint_pair pairs[6];
  int np = 0;

  if (ui->osk.open) {
    if (ui->input_mode == DP_UI_INPUT_PAD) {
      pairs[np++] = (footer_hint_pair){ NULL, "A", -1, 0, "Type" };
      pairs[np++] = (footer_hint_pair){ NULL, "X", -1, 0, "Bksp" };
      pairs[np++] = (footer_hint_pair){ NULL, "Y", -1, 0, "Space" };
      pairs[np++] = (footer_hint_pair){ NULL, NULL, DP_ICON_PAD_MENU, 0, "Done" };
      pairs[np++] = (footer_hint_pair){ NULL, "B", -1, 0, "Close" };
    } else {
      pairs[np++] = (footer_hint_pair){ NULL, NULL, -1, 1, "Move" };
      pairs[np++] = (footer_hint_pair){ "Enter", NULL, -1, 0, "Key" };
      pairs[np++] = (footer_hint_pair){ "Esc", NULL, -1, 0, "Close" };
    }
  } else if (ui->shelf_focused) {
    pairs[np++] = (footer_hint_pair){ NULL, "D-pad", -1, 1, "Switch" };
    pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Pick" };
    pairs[np++] = (footer_hint_pair){ "Down", "B", -1, 0, "Games" };
  } else if (at_sys) {
    pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Open" };
    if (ui->input_mode == DP_UI_INPUT_PAD) {
      pairs[np++] = (footer_hint_pair){ NULL, "LB", -1, 0, "Tabs" };
    } else {
      pairs[np++] = (footer_hint_pair){ "G", NULL, -1, 0, "Get" };
    }
  } else if (vis_count > 0 && cat) {
    int vpos = find_visible_pos(vis, vis_count, ui->selected);
    const dp_catalog_game *g = &cat->games[vis[vpos]];
    const char *view_lbl = ui->grid_mode ? "Row" : "Grid";
    if (ui->tab_idx == 1) {
      pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Details" };
      pairs[np++] = (footer_hint_pair){ "L/R", "LB", -1, 0, "Tabs" };
    } else if (ui->shelf == DP_CATALOG_SHELF_CONTINUE && !ui->search_active && g->copies_ready) {
      pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Play" };
      pairs[np++] = (footer_hint_pair){ "I", "X", -1, 0, "Details" };
      if (ui->input_mode != DP_UI_INPUT_PAD) {
        pairs[np++] = (footer_hint_pair){ "F", NULL, -1, 0, "Favorite" };
        pairs[np++] = (footer_hint_pair){ "Tab", NULL, -1, 0, view_lbl };
      } else {
        pairs[np++] = (footer_hint_pair){ NULL, "LB", -1, 0, "Tabs" };
      }
    } else if (g->copies_ready) {
      pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Details" };
      pairs[np++] = (footer_hint_pair){ "F5", NULL, DP_ICON_PAD_MENU, 0, "Play" };
      if (ui->input_mode != DP_UI_INPUT_PAD) {
        pairs[np++] = (footer_hint_pair){ "F", NULL, -1, 0, "Favorite" };
        if (!ui->search_active) pairs[np++] = (footer_hint_pair){ "Tab", NULL, -1, 0, view_lbl };
      }
    } else {
      pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Setup copy" };
      if (ui->input_mode != DP_UI_INPUT_PAD) {
        pairs[np++] = (footer_hint_pair){ "F", NULL, -1, 0, "Favorite" };
        if (!ui->search_active) pairs[np++] = (footer_hint_pair){ "Tab", NULL, -1, 0, view_lbl };
      }
    }
  } else if (!cat || cat->count == 0u) {
    pairs[np++] = (footer_hint_pair){ "Enter", "A", -1, 0, "Get Dreamports" };
  }

  if (np == 0) return;

  int pair_w[6];
  int fit_count = 0;
  int total_w = 0;
  for (int i = 0; i < np; i++) {
    int cw = footer_chip_width(&pairs[i], ui->input_mode);
    int tw = dp_font_measure(DP_FONT_11_5, pairs[i].text);
    int pw = (cw > 0 ? (cw + 6) : 0) + tw;
    int add = (fit_count > 0 ? 16 : 0) + pw;
    if (total_w + add > span_w) break;
    pair_w[i] = pw;
    total_w += add;
    fit_count++;
  }
  if (fit_count == 0) return;

  int x = (lay->w - total_w) / 2;
  if (x < left_end) x = left_end;
  if (x + total_w > right_start) x = right_start - total_w;
  int cy = lay->corner_y;
  int ch = lay->corner_h;
  int text_y = cy + dp_font_line_top(DP_FONT_11_5, ch);

  for (int i = 0; i < fit_count; i++) {
    if (i > 0) x += 16;
    const footer_hint_pair *p = &pairs[i];
    int cw = footer_chip_width(p, ui->input_mode);
    if (cw > 0) {
      if (ui->input_mode == DP_UI_INPUT_PAD) {
        if (p->pad_icon >= 0) {
          int ky = cy + (ch - 22) / 2;
          dp_ui_draw_notched_box(fb, lay->w, lay->h, x + 2, ky + 2, 20, 18, pal->chip, pal->chip, 2);
          dp_ui_draw_pixel_icon(fb, lay->w, lay->h, x + 2 + (20 - 10) / 2, ky + 2 + (18 - 8) / 2,
                                1, (dp_ui_icon_id)p->pad_icon, pal->on_chip);
        } else {
          dp_ui_draw_pad_chip_raw(fb, lay->w, lay->h, x, cy + (ch - 20) / 2, p->pad_label, 0u, pal);
        }
      } else if (p->is_arrows) {
        dp_ui_draw_arrow_keycap(fb, lay->w, lay->h, x, cy + (ch - 22) / 2, pal);
      } else {
        (void)dp_ui_draw_keycap(fb, lay->w, lay->h, x, cy + (ch - 22) / 2, p->key_label, pal, 0);
      }
      x += cw + 6;
    }
    dp_font_draw(fb, lay->w, lay->h, x, text_y, DP_FONT_11_5, pal->dim, p->text);
    x += pair_w[i] - (cw > 0 ? (cw + 6) : 0);
  }
}

/* how strongly Back and the system's name show as a system is entered or left, 0 to 1 (showInside()'s fades) */
static double inside_strength(const dp_catalog_ui *ui) {
  double aim = ui->inside_aim > 0 ? 1.0 : 0.0;
  if (ui->inside_ms == 0u) return aim;
  uint32_t dur = ui->inside_aim > 0 ? DP_TOK_MS_INSIDE_IN : DP_TOK_MS_INSIDE_OUT;
  uint32_t ms = ui->inside_ms - 1u;
  if (ms >= dur) return aim;
  return (double)ui->inside_from + (aim - (double)ui->inside_from) * ease_css((double)ms / (double)dur);
}

/* how far Settings and About still are from their place as they glide over for Back */
static double inside_shift(const dp_catalog_ui *ui) {
  if (ui->inside_ms == 0u || ui->inside_ms - 1u >= DP_TOK_MS_CORNER_GLIDE) return 0.0;
  double t = (double)(ui->inside_ms - 1u) / (double)DP_TOK_MS_CORNER_GLIDE;
  return (double)ui->inside_dx_from * (1.0 - ease_bezier(0.2, 0.9, 0.3, 1.0, t));
}

/* a corner button drawn at `opacity` of 255 over what is under it: what was there is kept, the button drawn, and the
   two mixed */
#define FADE_BOX_W 256
#define FADE_BOX_H 64
static uint32_t s_fade_under[FADE_BOX_W * FADE_BOX_H];

static void fade_box_keep(uint32_t *fb, int fw, int fh, int x, int y, int w, int h) {
  if (dp_canvas_on(fb)) {
    (void)dp_canvas_keep(fb, x, y, w, h);
    return;
  }
  for (int j = 0; j < h && j < FADE_BOX_H; j++) {
    for (int i = 0; i < w && i < FADE_BOX_W; i++) {
      int px = x + i, py = y + j;
      if (px >= 0 && py >= 0 && px < fw && py < fh) s_fade_under[j * FADE_BOX_W + i] = fb[py * fw + px];
    }
  }
}

static void fade_box_mix(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, int opacity) {
  if (opacity >= 255) return;
  if (dp_canvas_on(fb)) {
    dp_canvas_mix(fb, x, y, w, h, 255 - opacity);
    dp_canvas_drop(fb);
    return;
  }
  for (int j = 0; j < h && j < FADE_BOX_H; j++) {
    for (int i = 0; i < w && i < FADE_BOX_W; i++) {
      int px = x + i, py = y + j;
      if (px < 0 || py < 0 || px >= fw || py >= fh) continue;
      fb[py * fw + px] = mix_rgba(s_fade_under[j * FADE_BOX_W + i], fb[py * fw + px], (double)opacity / 255.0);
    }
  }
}

static int corner_inside_shift(const dp_catalog_ui *ui, const catalog_layout *lay) {
  int back_w = lay->show_back ? lay->btn_back_w : ui->inside_back_w;
  int shift = js_round(inside_shift(ui));
  if ((ui->inside_aim > 0) != (lay->show_back != 0)) {
    shift += ui->inside_aim > 0 ? back_w + 10 : -(back_w + 10);
  }
  return shift;
}

static void render_corners(
  const dp_catalog_ui *ui,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  int ch = lay->corner_h;
  int cy = lay->corner_y;
  dp_ui_input_mode cmode = lay->corners_icon_only ? DP_UI_INPUT_TOUCH : ui->input_mode;

  /* on the row, Back fades in as a system is entered and out where it stood as it is left */
  int on_row = ui->pane == DP_CATALOG_VIEW_ROW;
  double inside = on_row ? inside_strength(ui) : 1.0;
  int back_op = (int)(255.0 * inside + 0.5);
  int back_w = lay->show_back ? lay->btn_back_w : ui->inside_back_w;
  if ((on_row ? back_op > 0 : lay->show_back) && back_w > 0) {
    int hov = lay->show_back && (!on_row || ui->inside_aim > 0) &&
              point_in_box(ui->hover_x, ui->hover_y, lay->btn_back_x, cy, back_w, ch);
    int dy = (hov && ui->mouse_down) ? 2 : 0;
    int bx = DP_TOK_COL_PAD_NARROW_X;
    if (lay->show_back) bx = lay->btn_back_x;
    if (back_op < 255) fade_box_keep(fb, lay->w, lay->h, bx, cy + dy, back_w, ch + 2);
    dp_ui_draw_corner_for(fb, lay->w, lay->h, bx, cy + dy, back_w, ch,
                          DP_HINT_BACK, cmode, DP_ICON_BACK, pal->ink, hov, pal->line, pal);
    fade_box_mix(fb, lay->w, lay->h, bx, cy + dy, back_w, ch + 2, back_op);
  }

  if (ui->pane == DP_CATALOG_VIEW_ROW) {
    /* while the old row leaves, Settings and About keep the places they had with it */
    int shift = corner_inside_shift(ui, lay);
    {
      int sx = lay->btn_set_x + shift;
      int hov = point_in_box(ui->hover_x, ui->hover_y, sx, cy, lay->btn_set_w, ch);
      int dy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(fb, lay->w, lay->h, sx, cy + dy, lay->btn_set_w, ch,
                            DP_HINT_SETTINGS, cmode, DP_ICON_SETTINGS, pal->ink, hov, pal->line, pal);
    }

    {
      int ax = lay->btn_about_x + shift;
      int hov = point_in_box(ui->hover_x, ui->hover_y, ax, cy, lay->btn_about_w, ch);
      int dy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(fb, lay->w, lay->h, ax, cy + dy, lay->btn_about_w, ch,
                            DP_HINT_ABOUT, cmode, DP_ICON_INFO, pal->ink, hov, pal->line, pal);
    }

    {
      int hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_get_x, cy, lay->btn_get_w, ch);
      int dy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(fb, lay->w, lay->h, lay->btn_get_x, cy + dy, lay->btn_get_w, ch,
                            DP_HINT_GET, cmode, DP_ICON_GET, pal->ink, hov, pal->line, pal);
      if (ui->updates_available > 0) {
        /* 8x8 notched warning dot with 1px paper halo at top-right of Get button */
        int dx = lay->btn_get_x + lay->btn_get_w - 8;
        int dy_b = cy + dy - 1;
        dp_ui_fill_rect(fb, lay->w, lay->h, dx, dy_b - 1, 8, 10, pal->paper);
        dp_ui_fill_rect(fb, lay->w, lay->h, dx - 1, dy_b, 10, 8, pal->paper);
        dp_ui_fill_rect(fb, lay->w, lay->h, dx + 1, dy_b, 6, 8, pal->warn);
        dp_ui_fill_rect(fb, lay->w, lay->h, dx, dy_b + 1, 8, 6, pal->warn);
      }
    }

    {
      int hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_prof_x, cy, lay->btn_prof_w, ch);
      int dy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(fb, lay->w, lay->h, lay->btn_prof_x, cy + dy, lay->btn_prof_w, ch,
                            DP_HINT_PROFILE, cmode, DP_ICON_PROFILE, pal->ink, hov, pal->line, pal);
    }

    if (!ui->search_active && lay->btn_find_w > 0) {
      int hov = point_in_box(ui->hover_x, ui->hover_y, lay->btn_find_x, cy, lay->btn_find_w, ch);
      int dy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_corner_for(fb, lay->w, lay->h, lay->btn_find_x, cy + dy, lay->btn_find_w, ch,
                            DP_HINT_SEARCH, cmode, DP_ICON_SEARCH, pal->ink, hov, pal->line, pal);
    }
  }
}

/* Hover tooltips for icon-only corner buttons and the top-bar menu sounds toggle */
static void render_corner_tooltips(
  const dp_catalog_ui *ui,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  if (!ui || !lay || !pal || !fb) return;
  if (ui->hover_x < 0 || ui->hover_y < 0 || ui->mouse_down || ui->drag_moved || ui->quit_confirm_open) return;

  int ins_open = (ui->pane == DP_CATALOG_VIEW_INSPECT);
  int ins_wide = (lay->w > DP_TOK_BP_PHONE_W && lay->h > 500);
  if (!ins_open || ins_wide) {
    if (point_in_box(ui->hover_x, ui->hover_y, lay->btn_sound_x, lay->btn_sound_y,
                     lay->btn_sound_w, lay->btn_sound_h)) {
      dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_sound_x + lay->btn_sound_w / 2,
                         lay->btn_sound_y + lay->btn_sound_h, 0,
                         ui->sound_on ? "Menu sounds: On" : "Menu sounds: Off", pal);
      return;
    }
    if (!ins_open && ui->search_active && lay->osk_btn_w > 0 &&
        point_in_box(ui->hover_x, ui->hover_y, lay->osk_btn_x, lay->osk_btn_y,
                     lay->osk_btn_w, lay->osk_btn_h)) {
      dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->osk_btn_x + lay->osk_btn_w / 2,
                         lay->osk_btn_y + lay->osk_btn_h, 0,
                         ui->osk.open ? "Hide keyboard" : "On-screen keyboard", pal);
      return;
    }
  }

  int ch = lay->corner_h;
  int back_y = (ins_open && lay->w > DP_TOK_BP_PHONE_W && lay->h <= 500) ? (lay->h - 10 - ch) : lay->corner_y;
  if (lay->show_back && (!ins_open ? ui->inside_aim > 0 : 1) &&
      point_in_box(ui->hover_x, ui->hover_y, lay->btn_back_x, back_y, lay->btn_back_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_back_x + lay->btn_back_w / 2, back_y, 1, "Back", pal);
    return;
  }

  if (ins_open) return;

  if (lay->shelf_show && lay->shelf_has_right) {
    int sy = lay->shelf_y;
    int sh = lay->shelf_h;
    if (point_in_box(ui->hover_x, ui->hover_y, lay->btn_sort_x, sy - 3, lay->btn_sort_w, sh + 6)) {
      dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_sort_x + lay->btn_sort_w / 2,
                         sy + sh, 0, "Cycle sort order", pal);
      return;
    }
    if (lay->view_icon_only && point_in_box(ui->hover_x, ui->hover_y, lay->btn_view_x, sy - 3, lay->btn_view_w, sh + 6)) {
      int over_grid = (ui->hover_x >= lay->btn_view_x + lay->btn_view_w / 2);
      dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_view_x + lay->btn_view_w / 2,
                         sy + sh, 0, over_grid ? "Grid view" : "Row view", pal);
      return;
    }
  }

  int cy = lay->corner_y;
  int shift = corner_inside_shift(ui, lay);
  int sx = lay->btn_set_x + shift;
  int ax = lay->btn_about_x + shift;
  if (point_in_box(ui->hover_x, ui->hover_y, sx, cy, lay->btn_set_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, sx + lay->btn_set_w / 2, cy, 1, "Settings", pal);
  } else if (point_in_box(ui->hover_x, ui->hover_y, ax, cy, lay->btn_about_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, ax + lay->btn_about_w / 2, cy, 1, "About", pal);
  } else if (point_in_box(ui->hover_x, ui->hover_y, lay->btn_get_x, cy, lay->btn_get_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_get_x + lay->btn_get_w / 2, cy, 1,
                       ui->updates_available > 0 ? "Get Dreamports (updates)" : "Get Dreamports", pal);
  } else if (point_in_box(ui->hover_x, ui->hover_y, lay->btn_prof_x, cy, lay->btn_prof_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_prof_x + lay->btn_prof_w / 2, cy, 1, "Profile", pal);
  } else if (!ui->search_active && lay->btn_find_w > 0 &&
             point_in_box(ui->hover_x, ui->hover_y, lay->btn_find_x, cy, lay->btn_find_w, ch)) {
    dp_ui_draw_tooltip(fb, lay->w, lay->h, lay->btn_find_x + lay->btn_find_w / 2, cy, 1, "Search", pal);
  }
}

/* ---------- A game's page: InspectCard.astro and its rules in global.css, one to one ---------- */

/* the site's three ways of laying the page out: two halves, a phone held sideways with Back in a rail, and a phone */
enum { INS_WIDE = 0, INS_SIDEWAYS = 1, INS_PHONE = 2 };

/* what a key or a controller's button can land on, in the order the site's page has them */
enum {
  STOP_OWN = 0,
  STOP_PLAY = 1,
  STOP_EXTRA = 2,
  STOP_TROPHIES = 3,
  STOP_FACT_LINK = 4,
  STOP_LINK = 5,
  STOP_GP_TOGGLE = 6,
  STOP_PREVIEW = 7,
  STOP_BUILT_TOGGLE = 8,
  STOP_SOURCE = 9,
  STOP_LANG = 10,
  STOP_LEAD = 11,
  STOP_SWITCH = 12,
  STOP_MK_PLAY = 13,
  STOP_MK_COPY = 14,
  STOP_MK_TALK = 15,
  STOP_MK_GUIDE = 16,
  STOP_MK_OTHERS = 17,
  STOP_MK_OTHER_GP = 18,
  STOP_GP_PART = 19,
  STOP_GP_EVID = 20,
  STOP_BUILT_KIT = 21,
  STOP_BUILT_SOURCE = 22
};

#define INS_LINKS 3
#define INS_MAX_FACTS (3 + (int)DP_ENTRY_MAX_FACTS)
#define INS_MAX_STOPS 192
#define INS_MAX_TOKENS 48
#define INS_WHEEL_STEP 48
#define DP_SOURCE_URL "https://github.com/motherbyte/dreamports"
#define DP_MAKE_GUIDE_URL "https://github.com/motherbyte/dreamports#make-a-dreamport"
#define DP_CODE_URL "https://dreamports.net/code"

/* what only the launcher has, as links at the end of The game, as the site's own links are */
static const char *const INS_LINK_LABEL[INS_LINKS] = { "Change controls", "Assets", "Report a problem" };
static const int INS_LINK_ACT[INS_LINKS] = { DP_CATALOG_ACT_CONTROLS, DP_CATALOG_ACT_VIEWER, DP_CATALOG_ACT_REPORT };

typedef struct ins_stop {
  int kind;
  int index;
  int sub;
} ins_stop;

static const dp_proof_version *ins_active_version(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  if (!g || g->version_count == 0u) return NULL;
  int idx = (ui && ui->ins_lang_idx >= 0 && (uint32_t)ui->ins_lang_idx < g->version_count) ? ui->ins_lang_idx : 0;
  return &g->versions[idx];
}

static int ins_has_progress(const dp_catalog_game *g) {
  return g && (g->has_proof || g->kit[0] || g->source_count > 0u || g->preview_url[0]);
}

static int ins_has_credits(const dp_catalog_game *g) {
  return g && (g->developer[0] || g->publisher[0] || g->lead[0]);
}

static void ins_push_stop(ins_stop *out, int *n, int kind, int index, int sub) {
  if (*n >= INS_MAX_STOPS) return;
  if (out) {
    out[*n].kind = kind;
    out[*n].index = index;
    out[*n].sub = sub;
  }
  (*n)++;
}

static void ins_append_gp_links(ins_stop *out, int *n, const dp_proof_version *ver, int ver_sub) {
  if (ver && ver->part_count > 0u && ver->parts) {
    for (uint32_t i = 0u; i < ver->part_count; i++) {
      if (ver->parts[i].recording[0]) {
        ins_push_stop(out, n, STOP_GP_PART, (int)i, ver_sub);
      }
    }
  }
  int ev_n = 1; /* "How it's measured" is always present */
  if (ver && ver->has_port_map) ev_n++;
  if (ver && ver->has_recordings) ev_n++;
  for (int i = 0; i < ev_n; i++) {
    ins_push_stop(out, n, STOP_GP_EVID, i, ver_sub);
  }
}

static int ins_stops_impl(const dp_catalog_ui *ui, const dp_catalog_game *g, ins_stop *out) {
  int n = 0;
  if (!g) return 0;
  if (ui && ui->ins_is_make) {
    /* Visual top-to-bottom order on Make page */
    if (g->module_path[0] || g->ported > 0) {
      ins_push_stop(out, &n, STOP_MK_PLAY, 0, 0);
    }
    ins_push_stop(out, &n, STOP_MK_GUIDE, 0, 0);
    ins_push_stop(out, &n, STOP_MK_COPY, 0, 0);
    ins_push_stop(out, &n, STOP_MK_TALK, 0, 0);
    ins_push_stop(out, &n, STOP_GP_TOGGLE, 0, 0);
    if (ui->ins_parts_open) {
      const dp_proof_version *v0 = (g->version_count > 0u) ? &g->versions[0] : NULL;
      ins_append_gp_links(out, &n, v0, 0);
    }
    if (g->version_count > 1u) {
      ins_push_stop(out, &n, STOP_MK_OTHERS, 0, 0);
      if (ui->ins_others_open) {
        for (uint32_t i = 1u; i < g->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
          ins_push_stop(out, &n, STOP_MK_OTHER_GP, (int)i, 0);
          if ((ui->ins_other_parts_mask & (1u << i)) != 0u) {
            ins_append_gp_links(out, &n, &g->versions[i], (int)i);
          }
        }
      }
    }
    return n;
  }
  ins_push_stop(out, &n, STOP_OWN, 0, 0);
  ins_push_stop(out, &n, STOP_PLAY, 0, 0);
  for (uint32_t i = 0u; i < g->extra_count; i++) {
    ins_push_stop(out, &n, STOP_EXTRA, (int)i, 0);
  }
  if (g->achievement_count > 0u) {
    ins_push_stop(out, &n, STOP_TROPHIES, 0, 0);
  }
  int base_facts = (g->platform[0] || g->year[0] ? 1 : 0) + (g->needs[0] ? 1 : 0) + (g->controls ? 1 : 0);
  int plain_facts = base_facts;
  for (uint32_t i = 0u; i < g->fact_count; i++) {
    if (g->facts[i].label[0] && !g->facts[i].href[0]) plain_facts++;
  }
  int link_idx = plain_facts;
  for (uint32_t i = 0u; i < g->fact_count; i++) {
    if (g->facts[i].label[0] && g->facts[i].href[0]) {
      ins_push_stop(out, &n, STOP_FACT_LINK, link_idx++, 0);
    }
  }
  for (int i = 0; i < INS_LINKS; i++) {
    ins_push_stop(out, &n, STOP_LINK, i, 0);
  }
  if (ins_has_progress(g)) {
    ins_push_stop(out, &n, STOP_GP_TOGGLE, 0, 0);
    if (ui && ui->ins_parts_open) {
      ins_append_gp_links(out, &n, ins_active_version(ui, g), -1);
    }
    if (g->preview_url[0]) {
      ins_push_stop(out, &n, STOP_PREVIEW, 0, 0);
    }
    ins_push_stop(out, &n, STOP_BUILT_TOGGLE, 0, 0);
    if (ui && ui->ins_built_open) {
      if (g->kit[0]) ins_push_stop(out, &n, STOP_BUILT_KIT, 0, 0);
      for (uint32_t i = 0u; i < g->source_count; i++) {
        if (g->sources[i].name[0] && g->sources[i].href[0]) {
          ins_push_stop(out, &n, STOP_BUILT_SOURCE, (int)i, 0);
        }
      }
      ins_push_stop(out, &n, STOP_SOURCE, 0, 0);
    }
  }
  if (g->version_count > 1u) {
    for (uint32_t i = 0u; i < g->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
      ins_push_stop(out, &n, STOP_LANG, (int)i, 0);
    }
  }
  if (ins_has_credits(g) && g->lead[0]) {
    ins_push_stop(out, &n, STOP_LEAD, 0, 0);
  }
  return n;
}

static int ins_stops(const dp_catalog_ui *ui, const dp_catalog_game *g, ins_stop out[INS_MAX_STOPS]) {
  return ins_stops_impl(ui, g, out);
}

static int ins_stop_count(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  return ins_stops_impl(ui, g, NULL);
}

/* where a line of `style` in a line box `line` high (which may be a fraction) is drawn from, as dp_font_line_top */
static int ins_line_top(dp_font_style style, double line) {
  return dp_font_line_top(style, (int)floor(line));
}

/* Breaks `text` where its spaces are into lines no wider than `max_w`, as a browser wraps words: a word longer than
   the line stands on its own. Each line is `start[i]` and `len[i]` bytes, without the space it broke at. */
static int ins_wrap(dp_font_style style, const char *text, double max_w, int start[INS_MAX_LINES], int len[INS_MAX_LINES]) {
  int n = 0;
  if (!text || !text[0]) return 0;
  const char *p = text;
  while (*p && n < INS_MAX_LINES) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *line = p;
    const char *fit = NULL;
    const char *q = p;
    for (;;) {
      const char *word_end = q;
      while (*word_end && *word_end != ' ') word_end++;
      double wpx = (double)dp_font_measure_n(style, line, (size_t)(word_end - line));
      if (fit && wpx > max_w + 0.01) break;
      fit = word_end;
      if (!*word_end) break;
      q = word_end;
      while (*q == ' ') q++;
      if (!*q) break;
    }
    start[n] = (int)(line - text);
    len[n] = (int)(fit - line);
    n++;
    p = fit;
  }
  return n;
}

/* draws `n` bytes of `text`, as dp_font_draw draws a whole string */
static void ins_draw_n(uint32_t *fb, int fw, int fh, int x, int y, dp_font_style style, uint32_t rgba, const char *text, int n) {
  char buf[600];
  if (n <= 0) return;
  if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
  memcpy(buf, text, (size_t)n);
  buf[n] = '\0';
  dp_font_draw(fb, fw, fh, x, y, style, rgba, buf);
}

/* lines of `text` wrapped to `max_w`, each `line` high from `y` */
static void ins_draw_wrapped(uint32_t *fb, int fw, int fh, double x, double y, double max_w, double line,
                             dp_font_style style, uint32_t rgba, const char *text) {
  int st[INS_MAX_LINES], ln[INS_MAX_LINES];
  int n = ins_wrap(style, text, max_w, st, ln);
  for (int i = 0; i < n; i++) {
    ins_draw_n(fb, fw, fh, js_round(x), js_round(y + line * i) + ins_line_top(style, line), style, rgba, text + st[i], ln[i]);
  }
}

/* The game's name, word by word, with the word Dreamport in it as a tag (GameTitle.astro, .dp-tag). */
typedef struct ins_title {
  dp_font_style font, tag_font;
  double line;               /* its line's height */
  double tag_fs;             /* the tag's own size: half the name's, at least 11 */
  int count;
  const char *word[INS_MAX_TOKENS];
  int word_n[INS_MAX_TOKENS];
  int tag[INS_MAX_TOKENS];
  double w[INS_MAX_TOKENS];
  double space;
  int line_of[INS_MAX_TOKENS];
  int lines;
} ins_title;

/* how many lines the name takes no wider than `max_w`, keeping which line each word is on when `keep` */
static int ins_title_lines_at(ins_title *t, double max_w, int keep) {
  int line = 0;
  double x = 0.0;
  for (int i = 0; i < t->count; i++) {
    double next = (x > 0.0 ? x + t->space : 0.0) + t->w[i];
    if (x > 0.0 && next > max_w + 0.01) {
      line++;
      next = t->w[i];
    }
    x = next;
    if (keep) t->line_of[i] = line;
  }
  if (keep) t->lines = t->count > 0 ? line + 1 : 0;
  return t->count > 0 ? line + 1 : 0;
}

/* how wide `n` bytes of words are before rounding: the font's letters are all one width, as the site's are */
static double ins_words_w(dp_font_style font, const char *p, int n) {
  int letters = 0;
  for (int i = 0; i < n; i++) {
    if (((unsigned char)p[i] & 0xC0u) != 0x80u) letters++;
  }
  return dp_font_ch(font) * (double)letters;
}

static void ins_title_make(ins_title *t, const char *title, dp_font_style font, double px, double line, double max_w) {
  memset(t, 0, sizeof *t);
  t->font = font;
  t->line = line;
  t->tag_fs = px * 0.5 < 11.0 ? 11.0 : px * 0.5;
  t->tag_font = t->tag_fs >= 15.0 ? DP_FONT_15 : DP_FONT_11;
  t->space = dp_font_ch(font);
  const char *p = title ? title : "";
  while (*p && t->count < INS_MAX_TOKENS) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *e = p;
    while (*e && *e != ' ') e++;
    int n = (int)(e - p);
    int i = t->count++;
    t->word[i] = p;
    t->word_n[i] = n;
    t->tag[i] = (n == 9 && memcmp(p, "Dreamport", 9) == 0);
    t->w[i] = t->tag[i] ? t->tag_fs * 1.2 + ins_words_w(t->tag_font, "Dreamport", 9) : ins_words_w(font, p, n);
    p = e;
  }
  /* text-wrap: balance: as narrow as it can be without taking another line */
  int lines = ins_title_lines_at(t, max_w, 0);
  double w = max_w;
  if (lines > 1) {
    double lo = 1.0, hi = max_w;
    while (hi - lo > 1.0) {
      double mid = (lo + hi) / 2.0;
      if (ins_title_lines_at(t, mid, 0) <= lines) hi = mid;
      else lo = mid;
    }
    w = hi;
  }
  ins_title_lines_at(t, w, 1);
}

static void ins_title_draw(uint32_t *fb, int fw, int fh, const ins_title *t, double x, double y,
                           const dp_theme_palette *pal) {
  double pen = x;
  int at_line = -1;
  for (int i = 0; i < t->count; i++) {
    if (t->line_of[i] != at_line) {
      at_line = t->line_of[i];
      pen = x;
    } else {
      pen += t->space;
    }
    double top = y + t->line * at_line;
    int draw_y = js_round(top) + ins_line_top(t->font, t->line);
    double base = (double)(draw_y + dp_font_baseline(t->font));
    if (t->tag[i]) {
      /* an inline block raised 0.3 of its size, 0.15 of it over and under its words and 0.6 before and after,
         on a line 1.5 of its size */
      double fs = t->tag_fs;
      double tag_line = fs * 1.5;
      double tag_base = base - fs * 0.3;
      int asc_half = ins_line_top(t->tag_font, tag_line) + dp_font_baseline(t->tag_font);
      double box_top = tag_base - (double)asc_half - fs * 0.15;
      double box_h = tag_line + fs * 0.3;
      int bx0 = js_round(pen), bx1 = js_round(pen + t->w[i]);
      int by0 = js_round(box_top), by1 = js_round(box_top + box_h);
      dp_ui_fill_rect(fb, fw, fh, bx0, by0, bx1 - bx0, by1 - by0, pal->chip);
      dp_font_draw(fb, fw, fh, js_round(pen + fs * 0.6), js_round(tag_base) - dp_font_baseline(t->tag_font),
                   t->tag_font, pal->on_chip, "Dreamport");
    } else {
      ins_draw_n(fb, fw, fh, js_round(pen), draw_y, t->font, pal->ink, t->word[i], t->word_n[i]);
    }
    pen += t->w[i];
  }
}

typedef struct ins_fact {
  const char *label;
  char value[256];
  const char *href;
  const char *note;
  uint32_t controls;
  double y, h;
  double link_y, link_w;
} ins_fact;

typedef struct ins_layout {
  int mode;
  double view_y, view_h;     /* what the page's parts are cut to */
  int scroll_all;            /* a phone's page moves up as one, picture and all */
  int max_scroll;
  int scroll;
  double scroll_vis;
  /* the picture (.show-tile), and inside its frame the screen */
  double tile_x, tile_y, tile_s, tile_h, bz;
  /* the box to tick (.check) */
  double check_x, check_y, check_w, check_h;
  dp_font_style check_font;
  double check_line;
  /* Play (.btn) and the note under it (.gate-note) */
  double btn_x, btn_y, btn_w, btn_h, btn_gap;
  dp_font_style btn_font;
  double btn_line;
  double note_x, note_y, note_w;
  /* the words (.ins-text): the box they scroll in, and their column */
  double text_x, text_y, text_w, text_h, in_text_w;
  double fade_top, fade_bottom;
  int faded;
  ins_title title;
  double title_y;
  int has_fav_btn;
  double fav_x, fav_y, fav_sz;
  int has_play_meta;
  double play_meta_y;
  char play_meta_text[160];
  /* every box under the name is 2 in from the column's sides, with 16 inside */
  double box_x, box_w, in_x, in_w;
  /* Extras */
  int has_extras;
  double ex_y, ex_h, ex_row_y, ex_tile, ex_step, ex_line_y, ex_panel_y, ex_panel_h;
  int ex_cols;
  /* Achievements */
  double ach_y, ach_h, ach_head_y, ach_bar_y, ach_tiles_y, ach_tile;
  int ach_scale, ach_shown, ach_more;
  /* The game */
  double facts_y, facts_h, facts_dl_y, links_y, dd_x;
  ins_fact facts[INS_MAX_FACTS];
  int fact_count;
  /* Progress */
  int has_progress;
  double prog_y, prog_h;
  double prog_code_y;
  double prog_gp_y, prog_gp_sum_h, prog_gp_h;
  double prog_preview_y, prog_preview_h, prog_preview_w;
  double prog_built_y, prog_built_h;
  double prog_source_y, prog_source_w;
  /* Advanced (Play it in) */
  int has_advanced;
  double adv_y, adv_h, adv_seg_x, adv_seg_y, adv_seg_w, adv_seg_h, adv_desc_y;
  double adv_opt_x[DP_PROOF_MAX_VERSIONS], adv_opt_w[DP_PROOF_MAX_VERSIONS];
  /* Credits */
  int has_credits;
  double cred_y, cred_h, cred_dl_y;
  int cred_count;
  const char *cred_label[3];
  char cred_val[3][304];
  int cred_is_lead[3];
  double cred_row_y[3], cred_row_h[3];
  double cred_lead_y, cred_lead_w;
  /* Prose */
  int has_prose;
  double prose_y, prose_h;
  /* Make page (MakeCard.astro) */
  int is_make;
  int mk_can_play;
  double mk_help_y, mk_help_h;
  double mk_intro_y;
  double mk_copy_y, mk_copy_h;
  double mk_talk_y, mk_talk_w, mk_guide_x, mk_guide_y, mk_guide_w;
  double mk_guide2_x, mk_guide2_y, mk_guide2_w;
  double mk_lang0_y, mk_next0_y;
  double mk_others_y, mk_others_h;
  double mk_others_body_y, mk_others_clip_h;
  double mk_olang_y[DP_PROOF_MAX_VERSIONS];
  double mk_ocode_y[DP_PROOF_MAX_VERSIONS];
  double mk_ogp_y[DP_PROOF_MAX_VERSIONS];
  double mk_ogp_h[DP_PROOF_MAX_VERSIONS];
  double mk_onext_y[DP_PROOF_MAX_VERSIONS];
  /* Back */
  int back_y;
} ins_layout;

/* 16x16 copy / copied-checkmark icon matching MakeCard.astro:80-83 (.mk-icon) */
static void ins_draw_copy_icon(uint32_t *fb, int fw, int fh, int x, int y, int copied, uint32_t col) {
  if (!copied) {
    /* M5 1h10v10h-2V3H5z M1 5h10v10H1z (with 6x6 hollow center at 3,7) */
    dp_ui_fill_rect(fb, fw, fh, x + 5, y + 1, 10, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 13, y + 3, 2, 8, col);
    dp_ui_fill_rect(fb, fw, fh, x + 1, y + 5, 10, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 1, y + 13, 10, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 1, y + 7, 2, 6, col);
    dp_ui_fill_rect(fb, fw, fh, x + 9, y + 7, 2, 6, col);
  } else {
    /* M2 7h2v2H2z M4 9h2v2H4z M6 11h2v2H6z M8 9h2v2H8z M10 7h2v2h-2z M12 5h2v2h-2z M14 3h2v2h-2z */
    dp_ui_fill_rect(fb, fw, fh, x + 2, y + 7, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 4, y + 9, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 6, y + 11, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 8, y + 9, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 10, y + 7, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 12, y + 5, 2, 2, col);
    dp_ui_fill_rect(fb, fw, fh, x + 14, y + 3, 2, 2, col);
  }
}

/* Matches partsSummary() in src/lib/dreamports.ts:241-248 */
static void ins_format_parts_summary(const dp_proof_version *ver, const dp_catalog_game *g, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  uint32_t total = ver ? ver->total_parts : (g ? g->total_parts : 0u);
  uint32_t proven = ver ? ver->proven_parts : (g ? g->proven_parts : 0u);
  if (total == 0u) {
    snprintf(out, out_sz, "No parts listed yet.");
    return;
  }
  const char *next = NULL;
  if (ver && ver->parts) {
    for (uint32_t i = 0u; i < ver->part_count; i++) {
      if (!ver->parts[i].proven && ver->parts[i].name[0]) {
        next = ver->parts[i].name;
        break;
      }
    }
  }
  if (next) {
    snprintf(out, out_sz, "%u of %u parts proven. Up next: %s.", (unsigned)proven, (unsigned)total, next);
  } else {
    snprintf(out, out_sz, "%u of %u parts proven.", (unsigned)proven, (unsigned)total);
  }
}

/* Pixel disclosure triangle (6x10 right-pointing when closed, 10x6 down-pointing when open; global.css:3679) */
/* A fold's arrow, turned `turn` of the way from pointing right (0, shut) to pointing down (1, open) about its middle, as
   CSS's rotate turns it: `chevron` 0 is .parts' 6 by 10 triangle (clip-path: polygon(0 0, 100% 50%, 0 100%)), 1 the
   10 by 10 stepped arrow of .mk-others (MakeCard.astro's path). (x, y) is the corner of its box as it rests shut, and
   a pixel is lit when its middle is inside, which gives the shut and open arrows pixel for pixel. */
static void ins_draw_fold_arrow(uint32_t *fb, int fw, int fh, int x, int y, double turn, int chevron, uint32_t col) {
  static const double TRI[][2] = { { 0, 0 }, { 6, 5 }, { 0, 10 } };
  static const double STEP[][2] = { { 2, 0 }, { 4, 0 }, { 4, 2 }, { 6, 2 }, { 6, 4 }, { 8, 4 }, { 8, 6 }, { 6, 6 },
                                     { 6, 8 }, { 4, 8 }, { 4, 10 }, { 2, 10 } };
  const double (*pt)[2] = chevron ? STEP : TRI;
  int n = chevron ? (int)(sizeof STEP / sizeof STEP[0]) : (int)(sizeof TRI / sizeof TRI[0]);
  double cx = chevron ? 5.0 : 3.0, cy = 5.0;
  if (turn < 0.0) turn = 0.0;
  if (turn > 1.0) turn = 1.0;
  double a = turn * 1.5707963267948966;
  double ca = cos(a), sa = sin(a);
  if (turn == 1.0) {
    ca = 0.0;
    sa = 1.0;
  }
  for (int py = -2; py < 12; py++) {
    int run = -100;
    for (int px = -4; px <= 12; px++) {
      int in = 0;
      if (px < 12) {
        /* the pixel's middle, turned back by the arrow's turn, against the arrow as it rests shut */
        double dx = (double)px + 0.5 - cx, dy = (double)py + 0.5 - cy;
        double lx = cx + dx * ca + dy * sa, ly = cy - dx * sa + dy * ca;
        for (int i = 0, j = n - 1; i < n; j = i++) {
          if ((pt[i][1] > ly) != (pt[j][1] > ly) &&
              lx < (pt[j][0] - pt[i][0]) * (ly - pt[i][1]) / (pt[j][1] - pt[i][1]) + pt[i][0]) {
            in = !in;
          }
        }
      }
      if (in && run == -100) run = px;
      if (!in && run != -100) {
        dp_ui_fill_rect(fb, fw, fh, x + run, y + py, px - run, 1, col);
        run = -100;
      }
    }
  }
}

/* Crisp 7x7 north-east arrow drawn in pixels since Monocraft omits U+2197 */
#define INS_EXT_ARROW_SPACE 12
static void ins_draw_ext_arrow(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col) {
  dp_ui_fill_rect(fb, fw, fh, x + 2, y, 5, 1, col);
  dp_ui_fill_rect(fb, fw, fh, x + 6, y, 1, 5, col);
  for (int i = 0; i < 7; i++) {
    dp_ui_fill_rect(fb, fw, fh, x + 6 - i, y + i, 1, 1, col);
  }
}

static void ins_draw_link_ex(uint32_t *fb, int fw, int fh, int x, int draw_y, const char *text,
                             uint32_t col, int ext, int hover, const dp_theme_palette *pal) {
  if (!text || !text[0]) return;
  uint32_t fg = (hover && pal) ? pal->ink : col;
  int tw = dp_font_measure(DP_FONT_13_5, text);
  dp_font_draw(fb, fw, fh, x, draw_y, DP_FONT_13_5, fg, text);
  if (ext) {
    ins_draw_ext_arrow(fb, fw, fh, x + tw + 5, draw_y + dp_font_baseline(DP_FONT_13_5) - 8, fg);
  }
  dp_ui_fill_rect(fb, fw, fh, x, draw_y + dp_font_baseline(DP_FONT_13_5) + 3,
                  tw + (ext ? INS_EXT_ARROW_SPACE : 0), hover ? 2 : 1, fg);
}

/* a meter as it shows right now: `num` its number's words and `frac` how much of its bar is filled, 0 to 1 */
static void ins_draw_meter_at(
  uint32_t *fb,
  int fw,
  int fh,
  double x,
  double y,
  double w,
  const char *label,
  int with_triangle,
  double tri_turn,
  const char *num,
  double frac,
  const dp_theme_palette *pal,
  uint8_t alpha,
  int hover
) {
  if (alpha == 0u) return;
  int ix = js_round(x);
  int head_y = js_round(y);
  int lbl_y = head_y + ins_line_top(DP_FONT_13_5, 20.0);
  if (with_triangle && hover) {
    dp_ui_blend_rect(fb, fw, fh, ix - 4, head_y - 2, js_round(w) + 8, 24, col_with_alpha(pal->hover, alpha));
  }
  uint32_t lbl_base = with_triangle ? (hover ? pal->ink : pal->blue) : pal->ink;
  uint32_t c_lbl = col_with_alpha(lbl_base, alpha);
  uint32_t c_ink = col_with_alpha(pal->ink, alpha);
  uint32_t c_line = col_with_alpha(pal->line, alpha);
  uint32_t c_blue = col_with_alpha(pal->blue, alpha);
  dp_font_draw(fb, fw, fh, ix, lbl_y, DP_FONT_13_5, c_lbl, label);
  if (with_triangle) {
    int lw = dp_font_measure(DP_FONT_13_5, label);
    ins_draw_fold_arrow(fb, fw, fh, ix + lw + 8, head_y + 5, tri_turn, 0, c_lbl);
  }
  int nw = dp_font_measure(DP_FONT_16, num);
  int head_base = ins_line_top(DP_FONT_13_5, 20.0) + dp_font_baseline(DP_FONT_13_5);
  int num_base = ins_line_top(DP_FONT_16, 20.0) + dp_font_baseline(DP_FONT_16);
  dp_font_draw(fb, fw, fh, js_round(x + w) - nw,
               head_y + (head_base - num_base) + ins_line_top(DP_FONT_16, 20.0), DP_FONT_16, c_ink, num);
  int bx0 = js_round(x), by0 = js_round(y + 26.0), bw0 = js_round(x + w) - bx0;
  dp_ui_fill_rect(fb, fw, fh, bx0, by0, bw0, 10, c_line);
  if (frac > 0.0) {
    if (frac > 1.0) frac = 1.0;
    int fill = js_round(x + w * frac) - bx0;
    if (fill < 1) fill = 1;
    dp_ui_fill_rect(fb, fw, fh, bx0, by0, fill, 10, c_blue);
  }
}

static void ins_draw_meter_ex(
  uint32_t *fb,
  int fw,
  int fh,
  double x,
  double y,
  double w,
  const char *label,
  int with_triangle,
  double tri_turn,
  int percent_hundredths,
  const dp_theme_palette *pal,
  double bar_scale,
  int counting,
  uint8_t alpha,
  int hover
) {
  char num[32];
  dp_proof_format_percent(percent_hundredths, 0, num, sizeof num);
  double frac = (percent_hundredths > 0 && bar_scale > 0.001) ? ((double)percent_hundredths / 10000.0) * bar_scale : 0.0;
  /* while its bar fills, a number counts with it, as the bar's share of its track; a version not measured yet keeps
     its words (the site's first launcher, the Other languages fold's count()) */
  if (counting && percent_hundredths >= 0 && bar_scale < 1.0) {
    snprintf(num, sizeof num, "%d%%", (int)floor(frac * 100.0 + 0.5));
  }
  ins_draw_meter_at(fb, fw, fh, x, y, w, label, with_triangle, tri_turn, num, frac, pal, alpha, hover);
}

/* Progress's two numbers on a game's page, `n` 0 for Code ported and 1 for Gameplay proven, as they show right now:
   after another language is picked each bar glides from the number it showed to the new version's `to`, the second
   a moment after the first, and its number counts with it, then says its own words again (progressOf() in
   the site's first launcher). One not measured yet keeps its words while its bar empties. */
static void ins_progress_shown(const dp_catalog_ui *ui, int n, int to, char *num, size_t num_sz, double *frac) {
  dp_proof_format_percent(to, 0, num, num_sz);
  double b = to > 0 ? (double)to / 10000.0 : 0.0;
  *frac = b;
  if (!ui || ui->lang_glide_ms == 0u) return;
  uint32_t ms = ui->lang_glide_ms - 1u;
  uint32_t wait = (uint32_t)DP_TOK_MS_PROGRESS_STAGGER * (uint32_t)n;
  if (ms >= wait + (uint32_t)DP_TOK_MS_PROGRESS_GLIDE) return;
  int from = ui->lang_from[n ? 1 : 0];
  double a = from > 0 ? (double)from / 10000.0 : 0.0;
  double t = ms <= wait ? 0.0 : (double)(ms - wait) / (double)DP_TOK_MS_PROGRESS_GLIDE;
  double e = ease_bezier((double)DP_TOK_PROGRESS_X1_PM / 1000.0, (double)DP_TOK_PROGRESS_Y1_PM / 1000.0,
                         (double)DP_TOK_PROGRESS_X2_PM / 1000.0, (double)DP_TOK_PROGRESS_Y2_PM / 1000.0, t);
  *frac = a + (b - a) * e;
  if (to >= 0) snprintf(num, num_sz, "%d%%", (int)floor(*frac * 100.0 + 0.5));
}

static void ins_draw_meter(
  uint32_t *fb,
  int fw,
  int fh,
  double x,
  double y,
  double w,
  const char *label,
  int with_triangle,
  double tri_turn,
  int percent_hundredths,
  const dp_theme_palette *pal,
  int hover
) {
  ins_draw_meter_ex(fb, fw, fh, x, y, w, label, with_triangle, tri_turn, percent_hundredths, pal, 1.0, 0, 255u, hover);
}

typedef struct ins_link_query {
  int want_kind; /* 0 = none, 1 = GP part, 2 = GP evidence, 3 = Built kit, 4 = Built source */
  int want_idx;
  int found;
  double x, y, w, h;
  char *out_url;
  size_t out_url_sz;
} ins_link_query;

/* Shared measure/draw/hit-test/query for expanded Gameplay proven parts + evidence links (Parts.astro) */
static double ins_parts_content(
  const dp_catalog_game *g,
  const dp_proof_version *ver,
  double x,
  double y,
  double w,
  uint32_t *fb,
  int fw,
  int fh,
  const dp_theme_palette *pal,
  int hit_x,
  int hit_y,
  char *out_url,
  size_t out_url_sz,
  ins_link_query *query
) {
  double cy = y;
  int st[INS_MAX_LINES], ln[INS_MAX_LINES];
  if (ver && ver->part_count > 0u && ver->parts) {
    cy += 10.0;
    double tx = x + (double)DP_TOK_COL_PAD_NARROW_X;
    double tw = w - (double)DP_TOK_COL_PAD_NARROW_X;
    if (tw < 60.0) tw = 60.0;
    for (uint32_t i = 0u; i < ver->part_count; i++) {
      const dp_proof_part *pt = &ver->parts[i];
      double py = cy + 2.0;
      int nlines = ins_wrap(DP_FONT_13_5, pt->name, tw, st, ln);
      if (nlines < 1) nlines = 1;
      int note_lines = pt->note[0] ? ins_wrap(DP_FONT_13_5, pt->note, tw, st, ln) : 0;
      double item_h = 20.0 * (double)(nlines + note_lines) + 4.0;
      int first_w = dp_font_measure(DP_FONT_13_5, pt->name);
      if ((double)first_w > tw) first_w = js_round(tw);
      if (query && query->want_kind == 1 && query->want_idx == (int)i && pt->recording[0]) {
        query->found = 1;
        query->x = tx;
        query->y = py + 3.0;
        query->w = (double)first_w;
        query->h = 20.0 * (double)nlines - 6.0;
        if (query->h < 14.0) query->h = 14.0;
        if (query->out_url && query->out_url_sz > 0u) {
          snprintf(query->out_url, query->out_url_sz, "%s/blob/main/games/%s/proof/recordings/%s.json",
                   DP_SOURCE_URL, g->game_id, pt->recording);
        }
        return cy - y;
      }
      if (fb && pal) {
        int hov = pt->recording[0] && hit_x >= js_round(tx) && hit_x < js_round(tx + tw) &&
                  hit_y >= js_round(py) && hit_y < js_round(py + 20.0 * (double)nlines);
        dp_ui_fill_rect(fb, fw, fh, js_round(x), js_round(py + 5.0), 10, 10, pt->proven ? pal->blue : pal->line);
        uint32_t col = pt->recording[0] ? (hov ? pal->ink : pal->blue) : (pt->proven ? pal->ink : pal->dim);
        ins_draw_wrapped(fb, fw, fh, tx, py, tw, 20.0, DP_FONT_13_5, col, pt->name);
        if (pt->recording[0]) {
          int dy0 = js_round(py) + ins_line_top(DP_FONT_13_5, 20.0);
          dp_ui_fill_rect(fb, fw, fh, js_round(tx), dy0 + dp_font_baseline(DP_FONT_13_5) + 3,
                          first_w, hov ? 2 : 1, col);
        }
        if (pt->note[0]) {
          ins_draw_wrapped(fb, fw, fh, tx, py + 20.0 * (double)nlines, tw, 20.0, DP_FONT_13_5, pal->dim, pt->note);
        }
      } else if (out_url && pt->recording[0] && hit_x >= js_round(tx) && hit_x < js_round(tx + tw) &&
                 hit_y >= js_round(py) && hit_y < js_round(py + 20.0 * (double)nlines)) {
        snprintf(out_url, out_url_sz, "%s/blob/main/games/%s/proof/recordings/%s.json",
                 DP_SOURCE_URL, g->game_id, pt->recording);
        return -1.0;
      }
      cy += item_h;
    }
  }
  /* Evidence links row: The port map · The recordings · How it's measured */
  cy += 10.0;
  const char *ev_lbl[3];
  char ev_url[3][256];
  int ev_n = 0;
  const char *ver_path = (ver && strcmp(ver->language, "c") == 0) ? "c/proof" : "proof";
  if (ver && ver->has_port_map) {
    ev_lbl[ev_n] = "The port map";
    snprintf(ev_url[ev_n], sizeof ev_url[ev_n], "%s/blob/main/games/%s/%s/port-map.json",
             DP_SOURCE_URL, g->game_id, ver_path);
    ev_n++;
  }
  if (ver && ver->has_recordings) {
    ev_lbl[ev_n] = "The recordings";
    snprintf(ev_url[ev_n], sizeof ev_url[ev_n], "%s/tree/main/games/%s/proof/recordings",
             DP_SOURCE_URL, g->game_id);
    ev_n++;
  }
  ev_lbl[ev_n] = "How it's measured";
  snprintf(ev_url[ev_n], sizeof ev_url[ev_n], "%s/blob/main/docs/STANDARD.md#how-progress-is-measured", DP_SOURCE_URL);
  ev_n++;

  double pen = x;
  double row_y = cy;
  const char *sep = " \xC2\xB7 ";
  int sep_w = dp_font_measure(DP_FONT_13_5, sep);
  for (int i = 0; i < ev_n; i++) {
    int lw = dp_font_measure(DP_FONT_13_5, ev_lbl[i]);
    if (i > 0) {
      if (pen + (double)(sep_w + lw) > x + w + 0.5) {
        row_y += 20.0;
        pen = x;
      } else {
        if (fb && pal) {
          dp_font_draw(fb, fw, fh, js_round(pen), js_round(row_y) + ins_line_top(DP_FONT_13_5, 20.0),
                       DP_FONT_13_5, pal->dim, sep);
        }
        pen += (double)sep_w;
      }
    }
    if (query && query->want_kind == 2 && query->want_idx == i) {
      query->found = 1;
      query->x = pen;
      query->y = row_y + 3.0;
      query->w = (double)lw;
      query->h = 14.0;
      if (query->out_url && query->out_url_sz > 0u) {
        snprintf(query->out_url, query->out_url_sz, "%s", ev_url[i]);
      }
      return (row_y + 20.0) - y;
    }
    if (fb && pal) {
      int hov = hit_x >= js_round(pen) && hit_x < js_round(pen) + lw &&
                hit_y >= js_round(row_y) && hit_y < js_round(row_y + 20.0);
      ins_draw_link_ex(fb, fw, fh, js_round(pen), js_round(row_y) + ins_line_top(DP_FONT_13_5, 20.0),
                       ev_lbl[i], pal->blue, 0, hov, pal);
    } else if (out_url && hit_x >= js_round(pen) && hit_x < js_round(pen) + lw &&
               hit_y >= js_round(row_y) && hit_y < js_round(row_y + 20.0)) {
      snprintf(out_url, out_url_sz, "%s", ev_url[i]);
      return -1.0;
    }
    pen += (double)lw;
  }
  return (row_y + 20.0) - y;
}

/* Shared measure/draw/hit-test/query for expanded Built with list + Source code link (InspectCard.astro:162-173) */
static double ins_built_content(
  const dp_catalog_game *g,
  double x,
  double y,
  double w,
  uint32_t *fb,
  int fw,
  int fh,
  const dp_theme_palette *pal,
  int hit_x,
  int hit_y,
  double *out_source_y,
  double *out_source_w,
  char *out_url,
  size_t out_url_sz,
  ins_link_query *query
) {
  double cy = y + 10.0;
  int st[INS_MAX_LINES], ln[INS_MAX_LINES];

  if (g->kit[0]) {
    char kit_lbl[96];
    snprintf(kit_lbl, sizeof kit_lbl, "The %s", g->kit_name[0] ? g->kit_name : g->kit);
    int nlines = ins_wrap(DP_FONT_13_5, kit_lbl, w, st, ln);
    if (nlines < 1) nlines = 1;
    int lw = dp_font_measure(DP_FONT_13_5, kit_lbl);
    if ((double)lw > w) lw = js_round(w);
    if (query && query->want_kind == 3) {
      query->found = 1;
      query->x = x;
      query->y = cy + 3.0;
      query->w = (double)lw;
      query->h = 20.0 * (double)nlines - 6.0;
      if (query->h < 14.0) query->h = 14.0;
      if (query->out_url && query->out_url_sz > 0u) {
        snprintf(query->out_url, query->out_url_sz, "%s/tree/main/kit/%s", DP_SOURCE_URL, g->kit);
      }
      return cy - y;
    }
    if (fb && pal) {
      int hov = hit_x >= js_round(x) && hit_x < js_round(x + w) &&
                hit_y >= js_round(cy) && hit_y < js_round(cy + 20.0 * (double)nlines);
      uint32_t col = hov ? pal->ink : pal->blue;
      ins_draw_wrapped(fb, fw, fh, x, cy, w, 20.0, DP_FONT_13_5, col, kit_lbl);
      int dy0 = js_round(cy) + ins_line_top(DP_FONT_13_5, 20.0);
      dp_ui_fill_rect(fb, fw, fh, js_round(x), dy0 + dp_font_baseline(DP_FONT_13_5) + 3,
                      lw, hov ? 2 : 1, col);
    } else if (out_url && hit_x >= js_round(x) && hit_x < js_round(x + w) &&
               hit_y >= js_round(cy) && hit_y < js_round(cy + 20.0 * (double)nlines)) {
      snprintf(out_url, out_url_sz, "%s/tree/main/kit/%s", DP_SOURCE_URL, g->kit);
      return -1.0;
    }
    cy += 20.0 * (double)nlines + 6.0;
  }

  for (uint32_t i = 0u; i < g->source_count; i++) {
    const dp_entry_source *src = &g->sources[i];
    if (!src->name[0]) continue;
    int nlines = ins_wrap(DP_FONT_13_5, src->name, w, st, ln);
    if (nlines < 1) nlines = 1;
    char note[128];
    const char *how = (strcmp(src->use, "guide") == 0) ? "Read as a guide" : "Code brought in";
    const char *lic = (!src->license[0] || strcmp(src->license, "none") == 0) ? "no license" : src->license;
    snprintf(note, sizeof note, "%s, %s", how, lic);
    int note_lines = ins_wrap(DP_FONT_13_5, note, w, st, ln);
    if (note_lines < 1) note_lines = 1;
    int lw = dp_font_measure(DP_FONT_13_5, src->name);
    if ((double)lw > w) lw = js_round(w);
    if (query && query->want_kind == 4 && query->want_idx == (int)i && src->href[0]) {
      query->found = 1;
      query->x = x;
      query->y = cy + 3.0;
      query->w = (double)lw;
      query->h = 20.0 * (double)nlines - 6.0;
      if (query->h < 14.0) query->h = 14.0;
      if (query->out_url && query->out_url_sz > 0u) {
        snprintf(query->out_url, query->out_url_sz, "%s", src->href);
      }
      return cy - y;
    }
    if (fb && pal) {
      int hov = src->href[0] && hit_x >= js_round(x) && hit_x < js_round(x + w) &&
                hit_y >= js_round(cy) && hit_y < js_round(cy + 20.0 * (double)nlines);
      uint32_t col = src->href[0] ? (hov ? pal->ink : pal->blue) : pal->ink;
      ins_draw_wrapped(fb, fw, fh, x, cy, w, 20.0, DP_FONT_13_5, col, src->name);
      if (src->href[0]) {
        int dy0 = js_round(cy) + ins_line_top(DP_FONT_13_5, 20.0);
        dp_ui_fill_rect(fb, fw, fh, js_round(x), dy0 + dp_font_baseline(DP_FONT_13_5) + 3,
                        lw, hov ? 2 : 1, col);
      }
      ins_draw_wrapped(fb, fw, fh, x, cy + 20.0 * (double)nlines, w, 20.0, DP_FONT_13_5, pal->dim, note);
    } else if (out_url && src->href[0] && hit_x >= js_round(x) && hit_x < js_round(x + w) &&
               hit_y >= js_round(cy) && hit_y < js_round(cy + 20.0 * (double)nlines)) {
      snprintf(out_url, out_url_sz, "%s", src->href);
      return -1.0;
    }
    cy += 20.0 * (double)(nlines + note_lines) + 6.0;
  }

  cy += 4.0;
  const char *src_lbl = "Source code";
  int sw = dp_font_measure(DP_FONT_13_5, src_lbl) + INS_EXT_ARROW_SPACE;
  if (out_source_y) *out_source_y = cy;
  if (out_source_w) *out_source_w = (double)sw;
  if (fb && pal) {
    int hov = hit_x >= js_round(x) && hit_x < js_round(x) + sw &&
              hit_y >= js_round(cy) && hit_y < js_round(cy + 20.0);
    ins_draw_link_ex(fb, fw, fh, js_round(x), js_round(cy) + ins_line_top(DP_FONT_13_5, 20.0),
                     src_lbl, pal->blue, 1, hov, pal);
  }
  cy += 20.0;
  return cy - y;
}

/* Strips inline markdown punctuation (**bold**, *em*, `code`, [label](url) -> label) cleanly */
static void ins_strip_md(const char *src, size_t slen, char *out, size_t out_sz) {
  size_t o = 0u;
  for (size_t i = 0u; i < slen && o + 1u < out_sz; ) {
    if (src[i] == '[') {
      size_t close_b = i + 1u;
      while (close_b < slen && src[close_b] != ']') close_b++;
      if (close_b + 1u < slen && src[close_b] == ']' && src[close_b + 1u] == '(') {
        size_t close_p = close_b + 2u;
        while (close_p < slen && src[close_p] != ')') close_p++;
        if (close_p < slen && src[close_p] == ')') {
          for (size_t k = i + 1u; k < close_b && o + 1u < out_sz; k++) out[o++] = src[k];
          i = close_p + 1u;
          continue;
        }
      }
    }
    if (src[i] == '*' || src[i] == '`') { i++; continue; }
    out[o++] = src[i++];
  }
  out[o] = '\0';
}

/* Shared measure/draw pass for entry.md markdown body (.prose in global.css:2182-2270) */
static double ins_prose_pass(
  const char *body,
  double x,
  double y,
  double w,
  uint32_t *fb,
  int fw,
  int fh,
  const dp_theme_palette *pal
) {
  if (!body || !body[0]) return 0.0;
  double cy = y;
  int first_block = 1;
  int ord_idx = 0;
  const char *p = body;
  int st[INS_MAX_LINES], ln[INS_MAX_LINES];
  char clean[512];

  while (*p) {
    while (*p == '\r' || *p == '\n') p++;
    if (!*p) break;
    const char *ls = p;
    while (*p && *p != '\r' && *p != '\n') p++;
    size_t ll = (size_t)(p - ls);
    while (ll > 0u && (*ls == ' ' || *ls == '\t')) { ls++; ll--; }
    if (ll == 0u) continue;

    if (ls[0] == '#') {
      ord_idx = 0;
      size_t h = 0u;
      while (h < ll && ls[h] == '#') h++;
      while (h < ll && (ls[h] == ' ' || ls[h] == '\t')) h++;
      ins_strip_md(ls + h, ll - h, clean, sizeof clean);
      cy += first_block ? 2.0 : 30.0;
      int n = ins_wrap(DP_FONT_16, clean, w, st, ln);
      if (n < 1) n = 1;
      if (fb && pal) ins_draw_wrapped(fb, fw, fh, x, cy, w, 26.0, DP_FONT_16, pal->ink, clean);
      cy += 26.0 * (double)n;
      first_block = 0;
    } else if (ll >= 2u && (ls[0] == '-' || ls[0] == '*') && ls[1] == ' ') {
      ord_idx = 0;
      ins_strip_md(ls + 2u, ll - 2u, clean, sizeof clean);
      cy += first_block ? 0.0 : 12.0;
      int n = ins_wrap(DP_FONT_15, clean, w - 24.0, st, ln);
      if (n < 1) n = 1;
      if (fb && pal) {
        dp_ui_fill_rect(fb, fw, fh, js_round(x + 2.0), js_round(cy + 9.0), 6, 6, pal->sky);
        ins_draw_wrapped(fb, fw, fh, x + 24.0, cy, w - 24.0, 24.0, DP_FONT_15, pal->dim, clean);
      }
      cy += 24.0 * (double)n;
      first_block = 0;
    } else if (ls[0] >= '0' && ls[0] <= '9') {
      size_t d = 0u;
      while (d < ll && ls[d] >= '0' && ls[d] <= '9') d++;
      if (d + 1u < ll && ls[d] == '.' && ls[d + 1u] == ' ') {
        ord_idx++;
        ins_strip_md(ls + d + 2u, ll - (d + 2u), clean, sizeof clean);
        cy += first_block ? 0.0 : 12.0;
        int n = ins_wrap(DP_FONT_15, clean, w - 34.0, st, ln);
        if (n < 1) n = 1;
        if (fb && pal) {
          char num[12];
          snprintf(num, sizeof num, "%02d", ord_idx);
          dp_font_draw(fb, fw, fh, js_round(x), js_round(cy) + ins_line_top(DP_FONT_12_5, 24.0),
                       DP_FONT_12_5, pal->blue, num);
          ins_draw_wrapped(fb, fw, fh, x + 34.0, cy, w - 34.0, 24.0, DP_FONT_15, pal->dim, clean);
        }
        cy += 24.0 * (double)n;
        first_block = 0;
        continue;
      }
      ord_idx = 0;
      ins_strip_md(ls, ll, clean, sizeof clean);
      cy += first_block ? 0.0 : 10.0;
      int n = ins_wrap(DP_FONT_15, clean, w, st, ln);
      if (n < 1) n = 1;
      if (fb && pal) ins_draw_wrapped(fb, fw, fh, x, cy, w, 24.0, DP_FONT_15, pal->dim, clean);
      cy += 24.0 * (double)n;
      first_block = 0;
    } else {
      ord_idx = 0;
      ins_strip_md(ls, ll, clean, sizeof clean);
      cy += first_block ? 0.0 : 10.0;
      int n = ins_wrap(DP_FONT_15, clean, w, st, ln);
      if (n < 1) n = 1;
      if (fb && pal) ins_draw_wrapped(fb, fw, fh, x, cy, w, 24.0, DP_FONT_15, pal->dim, clean);
      cy += 24.0 * (double)n;
      first_block = 0;
    }
  }
  return cy - y;
}

static double ins_clamp(double v, double lo, double hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

/* the switch beside an extra's words, which only the launcher has. It is the site's own (.switch in
   src/styles/global.css): a 32 by 16 track in a 2 px frame, 36 by 20 as it shows, with 2 px of the button on each
   side of it. It stands in a column of its own at the right of the words, 18 px from them, as a switch with words
   under its name does on the site (.set-row and .set-text, ProfileCard.astro), so no line of them runs under it, and
   its frame stays level with the name's first line whichever extra is picked */
#define INS_SWITCH_W (DP_TOK_SWITCH_W + DP_TOK_FRAME_PX * 2)
#define INS_SWITCH_H (DP_TOK_SWITCH_H + DP_TOK_FRAME_PX * 2)
#define INS_SWITCH_PAD 2.0
#define INS_SWITCH_GAP ((double)DP_TOK_COL_PAD_NARROW_X)

static const char *ins_extra_needs(const dp_catalog_extra *ex) {
  return ex->needs[0] ? ex->needs : ex->needs_copy_label;
}

/* how wide an extra's words go: always leaves room for the switch (muted when locked) so text never jumps */
static double ins_extra_text_w(const ins_layout *L, const dp_catalog_extra *ex) {
  (void)ex;
  double w = L->in_w - (INS_SWITCH_W + 2.0 * INS_SWITCH_PAD + INS_SWITCH_GAP);
  return w > 1.0 ? w : 1.0;
}

/* the Needs tag's lines: one, or as many as its words take when they don't fit on one, as an inline-block's do */
static int ins_needs_lines(const char *chip, double text_w, int st[INS_MAX_LINES], int ln[INS_MAX_LINES]) {
  int n = ins_wrap(DP_FONT_12_5, chip, text_w - 16.0, st, ln);
  return n > 0 ? n : 1;
}

static double ins_extra_panel_h(const ins_layout *L, const dp_catalog_extra *ex) {
  int st[INS_MAX_LINES], ln[INS_MAX_LINES];
  double tw = ins_extra_text_w(L, ex);
  int name_lines = ins_wrap(DP_FONT_15, ex->name, tw, st, ln);
  if (name_lines < 1) name_lines = 1;
  int text_lines = ins_wrap(DP_FONT_14, ex->description, tw, st, ln);
  double h = 24.0 * name_lines + 4.0 + 22.0 * text_lines;
  const char *needs = ins_extra_needs(ex);
  if (needs[0]) {
    char chip[180];
    snprintf(chip, sizeof chip, "Needs %s", needs);
    h += 10.0 + 4.0 + 20.0 * ins_needs_lines(chip, tw, st, ln);
  }
  return h;
}

static void ins_compute(const dp_catalog_ui *ui, const dp_catalog_game *g, const catalog_layout *lay, ins_layout *L) {
  memset(L, 0, sizeof *L);
  double w = (double)lay->w, h = (double)lay->h;
  L->mode = (lay->w <= DP_TOK_BP_PHONE_W) ? INS_PHONE : (lay->h <= 500 ? INS_SIDEWAYS : INS_WIDE);
  L->back_y = lay->corner_y;

  double lx, left_w, rx, right_w;
  double hero;
  if (L->mode == INS_WIDE) {
    /* under the top bar and over the bar along the bottom: the picture big on the left, the words on the right */
    L->view_y = (double)lay->top_h;
    L->view_h = h - (double)lay->top_h - (double)lay->bot_h;
    double outer = w < 1240.0 ? w : 1240.0;
    double x0 = (w - outer) / 2.0 + (double)DP_TOK_COL_PAD_X;
    double cw = outer - (double)(DP_TOK_COL_PAD_X * 2);
    double gap = ins_clamp(w * 0.04, (double)DP_TOK_COL_PAD_X, 56.0);
    left_w = right_w = (cw - gap) / 2.0;
    lx = x0;
    rx = x0 + left_w + gap;
    hero = w * 0.42;
    if (hero > 540.0) hero = 540.0;
    if (hero > (h - 320.0) * 1.6) hero = (h - 320.0) * 1.6;
  } else if (L->mode == INS_SIDEWAYS) {
    /* the whole height, with Back in a rail of its own on the left */
    L->view_y = 0.0;
    L->view_h = h;
    double rail = 82.0;
    hero = (w - (double)DP_TOK_COL_PAD_NARROW_X - (double)DP_TOK_COL_PAD_X - rail) * 0.47;
    if (hero > (h - 156.0) * 1.54) hero = (h - 156.0) * 1.54;
    double outer = w < 1240.0 ? w : 1240.0;
    lx = (w - outer) / 2.0 + (double)DP_TOK_COL_PAD_NARROW_X + rail;
    left_w = hero;
    rx = lx + hero + 28.0;
    right_w = (w - outer) / 2.0 + outer - (double)DP_TOK_COL_PAD_X - rx;
    L->back_y = lay->h - 10 - lay->corner_h;
  } else {
    /* one column that moves up as one, over the bar along the bottom */
    L->view_y = 0.0;
    L->view_h = h - (double)lay->bot_h;
    L->scroll_all = 1;
    lx = rx = (double)DP_TOK_COL_PAD_PHONE_X;
    left_w = right_w = w - (double)(DP_TOK_COL_PAD_PHONE_X * 2);
    hero = w - (double)(DP_TOK_COL_PAD_PHONE_X * 2);
    if (hero > 460.0) hero = 460.0;
  }
  if (hero < 40.0) hero = 40.0;

  /* the picture: 0.028 of its width all round, and its screen 16:10 inside that (.show-tile) */
  L->tile_s = hero;
  L->bz = hero * 0.028;
  L->tile_h = (hero - L->bz * 2.0) * 0.625 + L->bz * 2.0;
  L->tile_x = (L->mode == INS_SIDEWAYS) ? lx : lx + (left_w - hero) / 2.0;

  L->is_make = ui->ins_is_make ? 1 : 0;
  L->mk_can_play = (L->is_make && (g->module_path[0] || g->ported > 0)) ? 1 : 0;

  /* the box to tick and Play, as wide as the picture (.gate-form), or Play it as it is on a Make page */
  int sideways = (L->mode == INS_SIDEWAYS);
  L->check_font = sideways ? DP_FONT_13_5 : DP_FONT_15;
  L->check_line = sideways ? 18.0 : 24.0;
  L->btn_font = sideways ? DP_FONT_13_5 : DP_FONT_15;
  /* Play's padlock and name sit 12 apart on a line of 15; on a phone 8 apart on a line of 20, and sideways 6 on 18 */
  L->btn_line = sideways ? 18.0 : (L->mode == INS_PHONE ? 20.0 : 15.0);
  L->btn_h = sideways ? 42.0 : (double)DP_TOK_BTN_H;
  L->btn_gap = sideways ? 6.0 : (L->mode == INS_PHONE ? 8.0 : 12.0);
  double form_w = hero < left_w ? hero : left_w;
  L->check_x = L->tile_x;
  L->check_w = form_w;
  {
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int lines = ins_wrap(L->check_font, g->own_copy_confirm, form_w - 30.0, st, ln);
    double words_h = L->check_line * (lines > 0 ? lines : 1);
    L->check_h = words_h > 40.0 ? words_h : 40.0;
  }
  double form_gap = sideways ? 6.0 : 10.0;
  double form_h = L->is_make
    ? (L->mk_can_play ? (L->btn_h + 4.0) : 0.0)
    : ((L->check_h + 4.0) + form_gap + (L->btn_h + 4.0) + 8.0 + 20.0);
  double tile_top;
  double show_bottom = 0.0;
  if (L->mode == INS_WIDE) {
    double gap = ins_clamp(h * 0.034, 20.0, 32.0);
    double stack = L->tile_h + (form_h > 0.0 ? gap + form_h : 0.0);
    tile_top = L->view_y + (L->view_h - 12.0 - stack) / 2.0;
    L->tile_y = tile_top;
    L->check_y = tile_top + L->tile_h + gap + 2.0;
  } else if (L->mode == INS_SIDEWAYS) {
    double stack = hero * 0.646 + (L->is_make ? (L->mk_can_play ? 58.0 : 0.0) : 104.0);
    double roof = (h - stack) / 2.0;
    if (roof < 22.0) roof = 22.0;
    L->tile_y = roof;
    L->check_y = roof + L->tile_h + 12.0 + 2.0;
  } else {
    L->tile_y = (double)DP_TOK_COL_PAD_NARROW_X;
    L->check_y = (double)DP_TOK_COL_PAD_NARROW_X + L->tile_h + (double)DP_TOK_COL_PAD_NARROW_X + 2.0;
  }
  L->btn_x = L->check_x;
  L->btn_w = form_w;
  L->btn_y = L->is_make ? L->check_y : (L->check_y + L->check_h + 2.0 + form_gap + 2.0);
  L->note_x = L->check_x;
  L->note_w = form_w;
  L->note_y = L->btn_y + L->btn_h + 2.0 + 8.0;
  show_bottom = L->is_make
    ? (L->mk_can_play ? (L->btn_y + L->btn_h + 2.0) : (L->tile_y + L->tile_h))
    : (L->note_y + 20.0);

  /* the words: 30 over them and 36 under on the right, faded at both ends; on a phone 24 over and 28 under */
  double pad_top, pad_bottom, pad_right;
  if (L->mode == INS_WIDE) {
    L->text_y = L->view_y;
    L->text_h = L->view_h;
    pad_top = 30.0; pad_bottom = (double)DP_TOK_FADE_PROSE_BOT_PX; pad_right = 6.0;
    L->fade_top = (double)DP_TOK_FADE_PROSE_TOP_PX; L->fade_bottom = (double)DP_TOK_FADE_PROSE_BOT_PX;
    L->faded = 1;
  } else if (L->mode == INS_SIDEWAYS) {
    L->text_y = 0.0;
    L->text_h = h;
    pad_top = L->tile_y; pad_bottom = 28.0; pad_right = 6.0;
    L->fade_top = 14.0; L->fade_bottom = 28.0;
    L->faded = 1;
  } else {
    L->text_y = show_bottom;
    L->text_h = 0.0;
    pad_top = 24.0; pad_bottom = 28.0; pad_right = 0.0;
  }
  L->text_x = rx;
  L->text_w = right_w;
  L->in_text_w = right_w - pad_right;

  /* the name: 30 on a line of 40, 6 under the top; 22 on 30 on a phone, and sideways lifted to the picture's top */
  double y = L->text_y + pad_top;
  L->has_fav_btn = (!L->is_make && L->in_text_w >= 160.0) ? 1 : 0;
  L->fav_sz = 34.0;
  L->fav_x = L->text_x + L->in_text_w - L->fav_sz;
  double title_max_w = L->has_fav_btn ? (L->in_text_w - L->fav_sz - 10.0) : L->in_text_w;
  if (L->mode == INS_WIDE) {
    ins_title_make(&L->title, g->title, DP_FONT_30, 30.0, 40.0, title_max_w);
    L->title_y = y + 6.0;
    L->fav_y = L->title_y + 3.0;
  } else {
    ins_title_make(&L->title, g->title, DP_FONT_22, 22.0, 30.0, title_max_w);
    L->title_y = y + (sideways ? -7.0 : 6.0);
    L->fav_y = L->title_y - 2.0;
  }
  y = L->title_y + L->title.line * L->title.lines;

  if (!L->is_make) {
    const dp_catalog_game_meta *meta = find_game_meta(ui, g);
    if (meta && (meta->play_time_sec > 0u || meta->launches > 0u)) {
      char dur[24], rel[32];
      format_play_duration(meta->play_time_sec, dur, sizeof dur);
      format_relative_played(ui->now_ms, meta->last_played_ms, rel, sizeof rel);
      L->play_meta_text[0] = '\0';
      size_t cur = 0u;
      if (dur[0]) {
        cur += (size_t)snprintf(L->play_meta_text + cur, sizeof L->play_meta_text - cur, "Played %s", dur);
      }
      if (rel[0] && cur + 4u < sizeof L->play_meta_text) {
        cur += (size_t)snprintf(L->play_meta_text + cur, sizeof L->play_meta_text - cur,
                                "%sLast played %s", cur ? " \xC2\xB7 " : "", rel);
      }
      if (meta->launches > 0u && cur + 4u < sizeof L->play_meta_text) {
        (void)snprintf(L->play_meta_text + cur, sizeof L->play_meta_text - cur,
                       "%s%u %s", cur ? " \xC2\xB7 " : "", (unsigned)meta->launches,
                       meta->launches == 1u ? "launch" : "launches");
      }
      if (L->play_meta_text[0]) {
        L->has_play_meta = 1;
        L->play_meta_y = y + 4.0;
        y = L->play_meta_y + 18.0;
      }
    }
  }

  L->box_x = L->text_x + 2.0;
  L->box_w = L->in_text_w - 4.0;
  L->in_x = L->box_x + 16.0;
  L->in_w = L->box_w - 32.0;

  if (L->is_make) {
    /* Make page (MakeCard.astro): Help make it box, then Progress box (primary language + Other languages) */
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    double hpad = (L->mode == INS_PHONE) ? (double)DP_TOK_COL_PAD_PHONE_X : 20.0;
    double hin_w = L->box_w - hpad * 2.0;
    L->mk_help_y = y + 22.0;
    double hy = L->mk_help_y + hpad + 26.0 + 14.0;
    L->mk_intro_y = hy;
    const char *intro = "Paste this into a coding agent, such as Claude Code or Codex. It sets everything up, makes a free piece of the game and sends it for you.";
    int ilines = ins_wrap(DP_FONT_13_5, intro, hin_w, st, ln);
    if (ilines < 1) ilines = 1;
    /* Locate inline "coding agent" link (offset 18, len 12), supporting wrap across two lines */
    L->mk_guide_x = L->box_x + hpad;
    L->mk_guide_y = L->mk_intro_y;
    L->mk_guide_w = (double)dp_font_measure(DP_FONT_13_5, "coding agent");
    L->mk_guide2_x = 0.0;
    L->mk_guide2_y = 0.0;
    L->mk_guide2_w = 0.0;
    int guide_found = 0;
    for (int li = 0; li < ilines; li++) {
      int ls = st[li], le = st[li] + ln[li];
      int hl0 = (ls < 18) ? 18 : ls;
      int hl1 = (le > 30) ? 30 : le;
      if (hl0 < hl1) {
        char pre[64];
        int plen = hl0 - ls;
        if (plen >= (int)sizeof pre) plen = (int)sizeof pre - 1;
        memcpy(pre, intro + ls, (size_t)plen);
        pre[plen] = '\0';
        char seg[32];
        int slen = hl1 - hl0;
        if (slen >= (int)sizeof seg) slen = (int)sizeof seg - 1;
        memcpy(seg, intro + hl0, (size_t)slen);
        seg[slen] = '\0';
        double gx = L->box_x + hpad + (double)dp_font_measure(DP_FONT_13_5, pre);
        double gy = L->mk_intro_y + 22.0 * (double)li;
        double gw = (double)dp_font_measure(DP_FONT_13_5, seg);
        if (!guide_found) {
          L->mk_guide_x = gx;
          L->mk_guide_y = gy;
          L->mk_guide_w = gw;
          guide_found = 1;
        } else {
          L->mk_guide2_x = gx;
          L->mk_guide2_y = gy;
          L->mk_guide2_w = gw;
          break;
        }
      }
    }
    hy += 22.0 * (double)ilines + 14.0;
    L->mk_copy_y = hy;
    char prompt[320];
    snprintf(prompt, sizeof prompt, "Set up %s and help me make %s.", DP_CODE_URL, g->title);
    int plines = ins_wrap(DP_FONT_14, prompt, hin_w - 64.0, st, ln);
    if (plines < 1) plines = 1;
    double ch = 24.0 + 21.0 * (double)plines;
    if (ch < (double)DP_TOK_BTN_H) ch = (double)DP_TOK_BTN_H;
    L->mk_copy_h = ch;
    hy += ch + 14.0;
    L->mk_talk_y = hy;
    L->mk_talk_w = (double)(dp_font_measure(DP_FONT_13_5, "Talk about it on GitHub") + INS_EXT_ARROW_SPACE);
    hy += 22.0;
    L->mk_help_h = hy + hpad - L->mk_help_y;
    y = L->mk_help_y + L->mk_help_h;

    L->has_progress = 1;
    L->prog_y = y + 24.0;
    double py = L->prog_y + 14.0 + 22.4;
    const dp_proof_version *v0 = (g->version_count > 0u) ? &g->versions[0] : NULL;
    L->mk_lang0_y = py + 14.0;
    py = L->mk_lang0_y + 22.0;
    L->prog_code_y = py + 12.0;
    py = L->prog_code_y + 36.0;
    L->prog_gp_y = py + 12.0;
    L->prog_gp_sum_h = 36.0;
    double gp0_extra = ui->ins_parts_open
      ? ins_parts_content(g, v0, L->in_x, L->prog_gp_y + 36.0, L->in_w, NULL, 0, 0, NULL, -1, -1, NULL, 0u, NULL)
      : 0.0;
    L->prog_gp_h = 36.0 + gp0_extra;
    py = L->prog_gp_y + L->prog_gp_h;
    L->mk_next0_y = py + 12.0;
    char sum0[256];
    ins_format_parts_summary(v0, g, sum0, sizeof sum0);
    int slines0 = ins_wrap(DP_FONT_13_5, sum0, L->in_w, st, ln);
    if (slines0 < 1) slines0 = 1;
    py = L->mk_next0_y + 20.0 * (double)slines0;

    if (g->version_count > 1u) {
      L->mk_others_y = py + 10.0;
      py = L->mk_others_y + 32.0;
      L->mk_others_body_y = py;
      L->mk_others_clip_h = 0.0;
      if (mk_others_visible(ui)) {
        double body_start = py;
        for (uint32_t vi = 1u; vi < g->version_count && vi < DP_PROOF_MAX_VERSIONS; vi++) {
          const dp_proof_version *vv = &g->versions[vi];
          py += (vi == 1u ? 4.0 : (double)DP_TOK_COL_PAD_NARROW_X);
          L->mk_olang_y[vi] = py + 8.0;
          py = L->mk_olang_y[vi] + 22.0;
          L->mk_ocode_y[vi] = py + 12.0;
          py = L->mk_ocode_y[vi] + 36.0;
          L->mk_ogp_y[vi] = py + 12.0;
          int oopen = (ui->ins_other_parts_mask & (1u << vi)) != 0u;
          double oextra = oopen
            ? ins_parts_content(g, vv, L->in_x, L->mk_ogp_y[vi] + 36.0, L->in_w, NULL, 0, 0, NULL, -1, -1, NULL, 0u, NULL)
            : 0.0;
          L->mk_ogp_h[vi] = 36.0 + oextra;
          py = L->mk_ogp_y[vi] + L->mk_ogp_h[vi];
          L->mk_onext_y[vi] = py + 12.0;
          char osum[256];
          ins_format_parts_summary(vv, g, osum, sizeof osum);
          int osl = ins_wrap(DP_FONT_13_5, osum, L->in_w, st, ln);
          if (osl < 1) osl = 1;
          py = L->mk_onext_y[vi] + 20.0 * (double)osl;
        }
        double full_h = py - body_start;
        L->mk_others_clip_h = full_h * mk_others_frac(ui);
        py = body_start + L->mk_others_clip_h;
      }
      L->mk_others_h = py - L->mk_others_y;
    }
    L->prog_h = py + 14.0 - L->prog_y;
    y = L->prog_y + L->prog_h;

    double end = y + pad_bottom;
    double room_end = L->view_y + L->view_h;
    int max_scroll = (int)ceil(end - room_end);
    L->max_scroll = max_scroll > 0 ? max_scroll : 0;
    L->scroll = ui->ins_scroll < 0 ? 0 : (ui->ins_scroll > L->max_scroll ? L->max_scroll : ui->ins_scroll);
    L->scroll_vis = (ui->motion == DP_MOTION_CALM)
      ? (double)L->scroll
      : ins_clamp(ui->ins_scroll_vis, 0.0, (double)L->max_scroll);
    return;
  }

  /* Extras: their name, a row of squares, then under a line the words of the one picked (.extras) */
  if (g->extra_count > 0u) {
    L->has_extras = 1;
    L->ex_y = y + 22.0;
    L->ex_row_y = L->ex_y + 14.0 + 22.4 + 12.0;
    L->ex_tile = (L->mode == INS_PHONE) ? 46.0 : (double)DP_TOK_BTN_H;
    L->ex_step = L->ex_tile + 4.0 + 8.0;
    int cols = (int)floor((L->in_w - 4.0 + 8.0) / L->ex_step);
    if (cols < 1) cols = 1;
    L->ex_cols = cols;
    int rows = ((int)g->extra_count + cols - 1) / cols;
    double row_h = (L->ex_tile + 4.0) * rows + 8.0 * (rows - 1);
    L->ex_line_y = L->ex_row_y + row_h + 14.0;
    L->ex_panel_y = L->ex_line_y + 2.0 + 12.0;
    for (uint32_t i = 0u; i < g->extra_count; i++) {
      double ph = ins_extra_panel_h(L, &g->extras[i]);
      if (ph > L->ex_panel_h) L->ex_panel_h = ph;
    }
    L->ex_h = L->ex_panel_y + L->ex_panel_h + 16.0 - L->ex_y;
    y = L->ex_y + L->ex_h;
  }

  /* Achievements: how many, a bar, and up to 8 56px squares of trophies (shrinking below 6), or None yet */
  L->ach_y = y + 24.0;
  L->ach_head_y = L->ach_y + 14.0;
  if (g->achievement_count > 0u) {
    L->ach_bar_y = L->ach_head_y + 22.4 + 8.0;
    L->ach_tiles_y = L->ach_bar_y + 10.0 + 14.0;
    int slots = (int)floor((L->in_w - 4.0 + 8.0) / 64.0);
    if (slots < 6) slots = 6;
    if (slots > INS_MAX_ACH_SLOTS) slots = INS_MAX_ACH_SLOTS;
    L->ach_tile = (L->in_w - 4.0 - 8.0 * (double)(slots - 1)) / (double)slots;
    if (L->ach_tile > 56.0) L->ach_tile = 56.0;
    L->ach_scale = L->in_w <= 319.0 ? 2 : 3;
    if ((int)g->achievement_count > slots) {
      L->ach_shown = slots - 1;
      L->ach_more = (int)g->achievement_count - L->ach_shown;
    } else {
      L->ach_shown = (int)g->achievement_count;
      L->ach_more = 0;
    }
    L->ach_h = L->ach_tiles_y + L->ach_tile + 2.0 + 16.0 - L->ach_y;
  } else {
    L->ach_h = 14.0 + 22.4 + 4.0 + 20.0 + 16.0;
  }
  y = L->ach_y + L->ach_h;

  /* The game: a line each, a name and what it says, then the links (Facts.astro) */
  L->facts_y = y + 24.0;
  L->facts_dl_y = L->facts_y + 14.0 + 22.4 + 10.0;
  L->dd_x = L->in_x + 13.5 * 7.4 + 16.0;
  double dd_w = L->in_x + L->in_w - L->dd_x;
  int nf = 0;
  if (g->platform[0] || g->year[0]) {
    L->facts[nf].label = "Original";
    snprintf(L->facts[nf].value, sizeof L->facts[nf].value, "%s%s%s", g->platform,
             (g->platform[0] && g->year[0]) ? ", " : "", g->year);
    nf++;
  }
  if (g->needs[0]) {
    L->facts[nf].label = "You need";
    snprintf(L->facts[nf].value, sizeof L->facts[nf].value, "%s", g->needs);
    nf++;
  }
  if (g->controls) {
    L->facts[nf].label = "Controls";
    L->facts[nf].controls = g->controls;
    nf++;
  }
  for (uint32_t i = 0u; i < g->fact_count && nf < INS_MAX_FACTS; i++) {
    if (!g->facts[i].label[0] || g->facts[i].href[0]) continue;
    L->facts[nf].label = g->facts[i].label;
    if (g->facts[i].value[0]) {
      snprintf(L->facts[nf].value, sizeof L->facts[nf].value, "%s", g->facts[i].value);
    }
    L->facts[nf].note = g->facts[i].note[0] ? g->facts[i].note : NULL;
    nf++;
  }
  L->fact_count = nf;
  double fy = L->facts_dl_y;
  for (int i = 0; i < nf; i++) {
    double body = 24.0;
    if (!L->facts[i].controls) {
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int lines = ins_wrap(DP_FONT_13_5, L->facts[i].value, dd_w, st, ln);
      int nlines = L->facts[i].note ? ins_wrap(DP_FONT_13_5, L->facts[i].note, dd_w, st, ln) : 0;
      body = 20.0 * (double)((lines > 0 ? lines : 1) + nlines);
    }
    L->facts[i].y = fy;
    L->facts[i].h = 2.0 + 8.0 + body + (i == nf - 1 ? 0.0 : 8.0);
    fy += L->facts[i].h;
  }
  /* Entry link facts (<ul class="fact-links"> in Facts.astro) sit right below the <dl>, before launcher links */
  double fl_y = (nf > 0 ? fy : L->facts_y + 14.0 + 22.4) + 12.0;
  for (uint32_t i = 0u; i < g->fact_count && nf < INS_MAX_FACTS; i++) {
    if (!g->facts[i].label[0] || !g->facts[i].href[0]) continue;
    int is_ext = (g->facts[i].href[0] != '/');
    L->facts[nf].label = g->facts[i].label;
    snprintf(L->facts[nf].value, sizeof L->facts[nf].value, "%s", g->facts[i].label);
    L->facts[nf].href = g->facts[i].href;
    L->facts[nf].note = g->facts[i].note[0] ? g->facts[i].note : NULL;
    L->facts[nf].link_y = fl_y;
    double lw = (double)(dp_font_measure(DP_FONT_13_5, g->facts[i].label) + (is_ext ? INS_EXT_ARROW_SPACE : 0));
    L->facts[nf].link_w = lw > L->in_w ? L->in_w : lw;
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int nlines = L->facts[nf].note ? ins_wrap(DP_FONT_13_5, L->facts[nf].note, L->in_w, st, ln) : 0;
    L->facts[nf].y = fl_y;
    L->facts[nf].h = 20.0 * (double)(1 + nlines);
    fl_y += L->facts[nf].h + 6.0;
    nf++;
  }
  L->fact_count = nf;
  L->links_y = fl_y;
  L->facts_h = L->links_y + 20.0 * INS_LINKS + 6.0 * (INS_LINKS - 1) + 14.0 - L->facts_y;
  y = L->facts_y + L->facts_h;

  /* Progress: Code ported, expandable Gameplay proven + parts, optional Team preview, expandable Built with */
  if (ins_has_progress(g)) {
    L->has_progress = 1;
    L->prog_y = y + 24.0;
    double py = L->prog_y + 14.0 + 22.4;
    L->prog_code_y = py + 12.0;
    py = L->prog_code_y + 36.0; /* 20px head + 6px gap + 10px bar */
    L->prog_gp_y = py + 12.0;
    L->prog_gp_sum_h = 36.0;
    double gp_extra = 0.0;
    if (ui->ins_parts_open) {
      gp_extra = ins_parts_content(g, ins_active_version(ui, g), L->in_x, L->prog_gp_y + 36.0, L->in_w,
                                   NULL, 0, 0, NULL, -1, -1, NULL, 0u, NULL);
    }
    L->prog_gp_h = 36.0 + gp_extra;
    py = L->prog_gp_y + L->prog_gp_h;
    if (g->preview_url[0]) {
      L->prog_preview_y = py + 12.0;
      char pnote[192];
      snprintf(pnote, sizeof pnote, "Not reviewed yet: play it only if you trust %.64s.", g->lead[0] ? g->lead : "the author");
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int nlines = ins_wrap(DP_FONT_13_5, pnote, L->in_w, st, ln);
      L->prog_preview_w = (double)(dp_font_measure(DP_FONT_13_5, "Team preview") + INS_EXT_ARROW_SPACE);
      L->prog_preview_h = 20.0 * (double)(1 + (nlines > 0 ? nlines : 1));
      py = L->prog_preview_y + L->prog_preview_h;
    }
    L->prog_built_y = py + 12.0;
    double built_extra = 0.0;
    if (ui->ins_built_open) {
      built_extra = ins_built_content(g, L->in_x, L->prog_built_y + 20.0, L->in_w, NULL, 0, 0, NULL,
                                      -1, -1, &L->prog_source_y, &L->prog_source_w, NULL, 0u, NULL);
    }
    L->prog_built_h = 20.0 + built_extra;
    L->prog_h = L->prog_built_y + L->prog_built_h + 14.0 - L->prog_y;
    y = L->prog_y + L->prog_h;
  }

  /* Advanced: Play it in language choice when a game has versions in more than one language */
  if (g->version_count > 1u) {
    L->has_advanced = 1;
    L->adv_y = y + 24.0;
    double ay = L->adv_y + 14.0 + 22.4 + 10.0;
    double seg_w = 0.0;
    for (uint32_t i = 0u; i < g->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
      const char *lbl = g->versions[i].label[0] ? g->versions[i].label : g->versions[i].language;
      double ow = (double)dp_font_measure(DP_FONT_13_5, lbl) + 24.0;
      L->adv_opt_w[i] = ow;
      seg_w += ow + (i > 0u ? 2.0 : 0.0);
    }
    L->adv_seg_w = seg_w;
    L->adv_seg_h = 32.0;
    L->adv_seg_x = L->in_x + L->in_w - 2.0 - seg_w;
    L->adv_seg_y = ay + 10.0;
    double ox = L->adv_seg_x;
    for (uint32_t i = 0u; i < g->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
      L->adv_opt_x[i] = ox;
      ox += L->adv_opt_w[i] + 2.0;
    }
    L->adv_desc_y = L->adv_seg_y + L->adv_seg_h + 10.0;
    const char *first_lang = g->versions[0].label[0] ? g->versions[0].label : "C";
    char desc[256];
    snprintf(desc, sizeof desc, "It is written in %s. Play opens the one in %s unless you pick %s.",
             g->version_count == 2u ? "two languages" : "more than one language",
             first_lang, g->version_count == 2u ? "the other" : "another");
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int dlines = ins_wrap(DP_FONT_13_5, desc, L->in_w, st, ln);
    L->adv_h = L->adv_desc_y + 20.0 * (double)(dlines > 0 ? dlines : 1) + 14.0 - L->adv_y;
    y = L->adv_y + L->adv_h;
  }

  /* Credits: Original by, Publisher, Made by (Credits.astro) */
  if (ins_has_credits(g)) {
    L->has_credits = 1;
    L->cred_y = y + 24.0;
    L->cred_dl_y = L->cred_y + 14.0 + 22.4 + 10.0;
    int nc = 0;
    if (g->developer[0]) {
      L->cred_label[nc] = "Original by";
      snprintf(L->cred_val[nc], sizeof L->cred_val[nc], "%s", g->developer);
      L->cred_is_lead[nc] = 0;
      nc++;
    }
    if (g->publisher[0]) {
      L->cred_label[nc] = "Publisher";
      snprintf(L->cred_val[nc], sizeof L->cred_val[nc], "%s%s%s", g->publisher, g->year[0] ? ", " : "", g->year);
      L->cred_is_lead[nc] = 0;
      nc++;
    }
    if (g->lead[0]) {
      L->cred_label[nc] = "Made by";
      snprintf(L->cred_val[nc], sizeof L->cred_val[nc], "%s", g->lead);
      L->cred_is_lead[nc] = 1;
      nc++;
    }
    L->cred_count = nc;
    double cy = L->cred_dl_y;
    for (int i = 0; i < nc; i++) {
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int lines = ins_wrap(DP_FONT_13_5, L->cred_val[i], dd_w, st, ln);
      double body = 20.0 * (double)(lines > 0 ? lines : 1);
      L->cred_row_y[i] = cy;
      L->cred_row_h[i] = 2.0 + 8.0 + body + (i == nc - 1 ? 0.0 : 8.0);
      if (L->cred_is_lead[i]) {
        L->cred_lead_y = cy + 2.0 + 8.0;
        double lw = (double)dp_font_measure(DP_FONT_13_5, L->cred_val[i]);
        L->cred_lead_w = lw > dd_w ? dd_w : lw;
      }
      cy += L->cred_row_h[i];
    }
    L->cred_h = cy + 14.0 - L->cred_y;
    y = L->cred_y + L->cred_h;
  }

  /* Optional entry.md prose body (.prose in global.css) */
  if (g->body && g->body[0]) {
    L->has_prose = 1;
    L->prose_y = y + 26.0;
    L->prose_h = ins_prose_pass(g->body, L->box_x, L->prose_y, L->box_w, NULL, 0, 0, NULL);
    y = L->prose_y + L->prose_h;
  }

  double end = y + pad_bottom;

  double room_end = L->view_y + L->view_h;
  int max_scroll = (int)ceil(end - room_end);
  L->max_scroll = max_scroll > 0 ? max_scroll : 0;
  L->scroll = ui->ins_scroll < 0 ? 0 : (ui->ins_scroll > L->max_scroll ? L->max_scroll : ui->ins_scroll);
  L->scroll_vis = (ui->motion == DP_MOTION_CALM)
    ? (double)L->scroll
    : ins_clamp(ui->ins_scroll_vis, 0.0, (double)L->max_scroll);
}

/* how far a stop's part of the page has moved up: the words always, the picture's side only on a phone */
static double ins_dy(const ins_layout *L, int kind) {
  if (kind == STOP_OWN || kind == STOP_PLAY || kind == STOP_MK_PLAY) return L->scroll_all ? -L->scroll_vis : 0.0;
  return -L->scroll_vis;
}

/* a stop's box before the page moves, to land on it, ring it and press it */
static int ins_stop_box(const dp_catalog_ui *ui, const ins_layout *L, const dp_catalog_game *g, ins_stop s,
                        double *x, double *y, double *bw, double *bh) {
  switch (s.kind) {
    case STOP_OWN:
      /* outer 2px border aligns cleanly with tile_x - 2 (x = 58 at 1280x760) */
      *x = L->check_x; *y = L->check_y + (L->check_h - 14.0) / 2.0; *bw = 14.0; *bh = 14.0;
      return 1;
    case STOP_PLAY:
    case STOP_MK_PLAY:
      if (s.kind == STOP_MK_PLAY && !L->mk_can_play) return 0;
      *x = L->btn_x; *y = L->btn_y; *bw = L->btn_w; *bh = L->btn_h;
      return 1;
    case STOP_MK_COPY: {
      double hpad = (L->mode == INS_PHONE) ? (double)DP_TOK_COL_PAD_PHONE_X : 20.0;
      *x = L->box_x + hpad;
      *y = L->mk_copy_y;
      *bw = L->box_w - hpad * 2.0;
      *bh = L->mk_copy_h;
      return 1;
    }
    case STOP_MK_TALK: {
      double hpad = (L->mode == INS_PHONE) ? (double)DP_TOK_COL_PAD_PHONE_X : 20.0;
      *x = L->box_x + hpad;
      *y = L->mk_talk_y + 3.0;
      *bw = L->mk_talk_w;
      *bh = 16.0;
      return 1;
    }
    case STOP_MK_GUIDE:
      if (L->mk_guide2_w > 0.0) {
        double x0 = L->mk_guide_x < L->mk_guide2_x ? L->mk_guide_x : L->mk_guide2_x;
        double x1a = L->mk_guide_x + L->mk_guide_w;
        double x1b = L->mk_guide2_x + L->mk_guide2_w;
        double x1 = x1a > x1b ? x1a : x1b;
        *x = x0;
        *y = L->mk_guide_y + 3.0;
        *bw = x1 - x0;
        *bh = (L->mk_guide2_y - L->mk_guide_y) + 16.0;
      } else {
        *x = L->mk_guide_x;
        *y = L->mk_guide_y + 3.0;
        *bw = L->mk_guide_w;
        *bh = 16.0;
      }
      return 1;
    case STOP_MK_OTHERS:
      if (g->version_count <= 1u) return 0;
      *x = L->in_x;
      *y = L->mk_others_y;
      *bw = (double)DP_TOK_COL_PAD_NARROW_X + (double)dp_font_measure(DP_FONT_13_5, "Other languages");
      *bh = 32.0;
      return 1;
    case STOP_MK_OTHER_GP:
      if (s.index < 1 || (uint32_t)s.index >= g->version_count || (uint32_t)s.index >= DP_PROOF_MAX_VERSIONS) return 0;
      *x = L->in_x;
      *y = L->mk_ogp_y[s.index];
      *bw = L->in_w;
      *bh = 36.0;
      return 1;
    case STOP_GP_PART:
    case STOP_GP_EVID: {
      if (!L->has_progress) return 0;
      const dp_proof_version *ver = NULL;
      double base_y = L->prog_gp_y + 36.0;
      if (L->is_make && s.sub >= 1 && (uint32_t)s.sub < g->version_count && (uint32_t)s.sub < DP_PROOF_MAX_VERSIONS) {
        if (!ui || !ui->ins_others_open || (ui->ins_other_parts_mask & (1u << (unsigned)s.sub)) == 0u) return 0;
        ver = &g->versions[s.sub];
        base_y = L->mk_ogp_y[s.sub] + 36.0;
      } else {
        if (!ui || !ui->ins_parts_open) return 0;
        ver = L->is_make ? (g->version_count > 0u ? &g->versions[0] : NULL) : ins_active_version(ui, g);
      }
      ins_link_query q;
      memset(&q, 0, sizeof q);
      q.want_kind = (s.kind == STOP_GP_PART) ? 1 : 2;
      q.want_idx = s.index;
      (void)ins_parts_content(g, ver, L->in_x, base_y, L->in_w, NULL, 0, 0, NULL, -1, -1, NULL, 0u, &q);
      if (!q.found) return 0;
      *x = q.x; *y = q.y; *bw = q.w; *bh = q.h;
      return 1;
    }
    case STOP_BUILT_KIT:
    case STOP_BUILT_SOURCE: {
      if (!L->has_progress || L->is_make || !ui || !ui->ins_built_open) return 0;
      ins_link_query q;
      memset(&q, 0, sizeof q);
      q.want_kind = (s.kind == STOP_BUILT_KIT) ? 3 : 4;
      q.want_idx = s.index;
      (void)ins_built_content(g, L->in_x, L->prog_built_y + 20.0, L->in_w, NULL, 0, 0, NULL,
                              -1, -1, NULL, NULL, NULL, 0u, &q);
      if (!q.found) return 0;
      *x = q.x; *y = q.y; *bw = q.w; *bh = q.h;
      return 1;
    }
    case STOP_EXTRA: {
      if (!L->has_extras || s.index < 0 || (uint32_t)s.index >= g->extra_count) return 0;
      int col = s.index % L->ex_cols, row = s.index / L->ex_cols;
      *x = L->in_x + 2.0 + 2.0 + L->ex_step * col;
      *y = L->ex_row_y + 2.0 + (L->ex_tile + 4.0 + 8.0) * row;
      *bw = L->ex_tile; *bh = L->ex_tile;
      return 1;
    }
    case STOP_TROPHIES: {
      if (g->achievement_count == 0u) return 0;
      int tiles = L->ach_shown + (L->ach_more > 0 ? 1 : 0);
      *x = L->in_x + 2.0; *y = L->ach_tiles_y;
      *bw = L->ach_tile * tiles + 8.0 * (tiles - 1); *bh = L->ach_tile;
      return 1;
    }
    case STOP_FACT_LINK:
      if (s.index < 0 || s.index >= L->fact_count || !L->facts[s.index].href) return 0;
      *x = L->in_x;
      *y = L->facts[s.index].link_y + 3.0;
      *bw = L->facts[s.index].link_w;
      *bh = 14.0;
      return 1;
    case STOP_LINK:
      if (s.index < 0 || s.index >= INS_LINKS) return 0;
      *x = L->in_x;
      *y = L->links_y + 26.0 * s.index + 3.0;
      *bw = (double)dp_font_measure(DP_FONT_13_5, INS_LINK_LABEL[s.index]);
      *bh = 14.0;
      return 1;
    case STOP_GP_TOGGLE:
      if (!L->has_progress) return 0;
      *x = L->in_x;
      *y = L->prog_gp_y;
      *bw = L->in_w;
      *bh = L->prog_gp_sum_h;
      return 1;
    case STOP_PREVIEW:
      if (!L->has_progress || !g->preview_url[0]) return 0;
      *x = L->in_x;
      *y = L->prog_preview_y + 3.0;
      *bw = L->prog_preview_w;
      *bh = 14.0;
      return 1;
    case STOP_BUILT_TOGGLE:
      if (!L->has_progress) return 0;
      *x = L->in_x;
      *y = L->prog_built_y;
      *bw = 18.0 + (double)dp_font_measure(DP_FONT_13_5, "Built with");
      *bh = 20.0;
      return 1;
    case STOP_SOURCE:
      if (!L->has_progress || L->prog_source_w <= 0.0) return 0;
      *x = L->in_x;
      *y = L->prog_source_y + 3.0;
      *bw = L->prog_source_w;
      *bh = 14.0;
      return 1;
    case STOP_LANG:
      if (!L->has_advanced || s.index < 0 || (uint32_t)s.index >= g->version_count) return 0;
      *x = L->adv_opt_x[s.index];
      *y = L->adv_seg_y;
      *bw = L->adv_opt_w[s.index];
      *bh = L->adv_seg_h;
      return 1;
    case STOP_LEAD:
      if (!L->has_credits || !g->lead[0]) return 0;
      *x = L->dd_x;
      *y = L->cred_lead_y + 3.0;
      *bw = L->cred_lead_w;
      *bh = 14.0;
      return 1;
    case STOP_SWITCH: {
      if (!L->has_extras) return 0;
      *x = L->in_x + L->in_w - INS_SWITCH_PAD - INS_SWITCH_W; *y = L->ex_panel_y + 2.0; *bw = INS_SWITCH_W; *bh = INS_SWITCH_H;
      return 1;
    }
    default:
      return 0;
  }
}

static void ins_box_px(double x, double y, double bw, double bh, int *x0, int *y0, int *w0, int *h0) {
  *x0 = js_round(x);
  *y0 = js_round(y);
  *w0 = js_round(x + bw) - *x0;
  *h0 = js_round(y + bh) - *y0;
}

/* the screen's picture as the site's `object-fit: cover` shows it: as wide as the screen, its top and bottom cut */
static void ins_draw_cover(dp_catalog_ui *ui, uint32_t *fb, int fw, int fh, int sx, int sy, int sw, int sh,
                           const dp_media_frame *src) {
  if (!src || !src->pixels || sw <= 0 || sh <= 0 || src->width <= 0 || src->height <= 0) return;
  double want = (double)sh / (double)sw;
  double has = (double)src->height / (double)src->width;
  dp_media_frame view = *src;
  if (has > want) {
    int keep = js_round((double)src->width * want);
    if (keep < 1) keep = 1;
    int cut = (src->height - keep) / 2;
    view.pixels = src->pixels + (size_t)cut * (size_t)src->width;
    view.height = keep;
  }
  blit_thumb_opacity(ui, fb, fw, fh, sx, sy, sw, sh, &view, 255);
}

/* the ways to play, as the site's icons for them, 24 by 24 and 16 apart (.ctl) */
static void ins_draw_controls(uint32_t *fb, int fw, int fh, int x, int y, uint32_t bits, uint32_t col) {
  static const char *const ICON[3] = { "keyboard", "gamepad", "pointer" };
  static const uint32_t BIT[3] = { DP_CONTROLS_KEYBOARD, DP_CONTROLS_CONTROLLER, DP_CONTROLS_TOUCH };
  for (int i = 0; i < 3; i++) {
    if (!(bits & BIT[i])) continue;
    dp_ui_draw_px_icon(fb, fw, fh, x, y, 24, dp_ui_px_icon_find(ICON[i]), col);
    x += 24 + 16;
  }
}

/* Earned trophies first, as the site's page puts them (src/scripts/profile.ts). */
static int ins_trophy_order(const dp_catalog_game *g, int out[INS_MAX_ACH_SLOTS]) {
  int n = 0;
  for (int pass = 0; pass < 2 && n < INS_MAX_ACH_SLOTS; pass++) {
    for (uint32_t i = 0u; i < g->achievement_count && n < INS_MAX_ACH_SLOTS; i++) {
      int earned = g->achievements ? g->achievements[i].earned : 0;
      if ((pass == 0) == (earned != 0)) out[n++] = earned;
    }
  }
  return n;
}

/* the words' part of the page, cut to `clip_y0`..`clip_y1` of the window and moved up by the page's scroll */
static void ins_draw_words(dp_catalog_ui *ui, const dp_catalog_game *g, const ins_layout *L,
                           const dp_theme_palette *pal, uint32_t *fb, int W, int clip_y0, int clip_y1,
                           const ins_stop *focus) {
  uint32_t *cb = fb + (size_t)clip_y0 * (size_t)W;
  int CH = clip_y1 - clip_y0;
  if (CH <= 0) return;
  double oy = -L->scroll_vis - (double)clip_y0;
  int in_clip = (ui->hover_x >= 0 && ui->hover_y >= clip_y0 && ui->hover_y < clip_y1);
  int hx = in_clip ? ui->hover_x : -10000;
  int hy_ptr = in_clip ? (ui->hover_y - clip_y0) : -10000;
  int x0, y0, w0, h0;

  ins_title_draw(cb, W, CH, &L->title, L->text_x, L->title_y + oy, pal);

  if (L->has_fav_btn) {
    const dp_catalog_game_meta *meta = find_game_meta(ui, g);
    int is_fav = (meta && meta->favorite) ? 1 : 0;
    int fx = js_round(L->fav_x);
    int fy = js_round(L->fav_y + oy);
    int fsz = js_round(L->fav_sz);
    int fhov = point_in_box(hx, hy_ptr, fx, fy, fsz, fsz);
    int fdy = (fhov && ui->mouse_down) ? 1 : 0;
    dp_ui_draw_notched_outer(cb, W, CH, fx, fy + fdy, fsz, fsz,
                             (is_fav || fhov) ? pal->hover : pal->paper,
                             (is_fav || fhov) ? pal->sky : pal->line);
    if (is_fav) {
      dp_ui_draw_star(cb, W, CH, fx + (fsz - 16) / 2, fy + fdy + (fsz - 17) / 2, 16, 17, 255);
    } else {
      int star_ico = dp_ui_px_icon_find("star");
      if (star_ico >= 0) {
        dp_ui_draw_px_icon(cb, W, CH, fx + (fsz - 16) / 2, fy + fdy + (fsz - 16) / 2, 16, star_ico,
                           fhov ? pal->ink : pal->dim);
      }
    }
  }
  if (L->has_play_meta && L->play_meta_text[0]) {
    dp_font_draw_clipped(cb, W, CH, js_round(L->text_x),
                         js_round(L->play_meta_y + oy) + ins_line_top(DP_FONT_12_5, 18.0),
                         js_round(L->in_text_w), DP_FONT_12_5, pal->dim, L->play_meta_text);
  }

  if (L->is_make) {
    /* Make page (MakeCard.astro): Help make it box, then Progress box */
    double hpad = (L->mode == INS_PHONE) ? (double)DP_TOK_COL_PAD_PHONE_X : 20.0;
    double hin_x = L->box_x + hpad;
    double hin_w = L->box_w - hpad * 2.0;

    ins_box_px(L->box_x, L->mk_help_y + oy, L->box_w, L->mk_help_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(hin_x), js_round(L->mk_help_y + hpad + oy) + ins_line_top(DP_FONT_16, 26.0),
                 DP_FONT_16, pal->ink, "Help make it");
    const char *intro = "Paste this into a coding agent, such as Claude Code or Codex. It sets everything up, makes a free piece of the game and sends it for you.";
    int guide_hov = point_in_box(hx, hy_ptr, js_round(L->mk_guide_x), js_round(L->mk_guide_y + oy),
                                 js_round(L->mk_guide_w), 22) ||
                    (L->mk_guide2_w > 0.0 &&
                     point_in_box(hx, hy_ptr, js_round(L->mk_guide2_x), js_round(L->mk_guide2_y + oy),
                                  js_round(L->mk_guide2_w), 22));
    {
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int ilines = ins_wrap(DP_FONT_13_5, intro, hin_w, st, ln);
      uint32_t gcol = guide_hov ? pal->ink : pal->blue;
      for (int li = 0; li < ilines; li++) {
        int ls = st[li], le = st[li] + ln[li];
        int dy = js_round(L->mk_intro_y + 22.0 * (double)li + oy) + ins_line_top(DP_FONT_13_5, 22.0);
        int base_y = dy + dp_font_baseline(DP_FONT_13_5) + 3;
        int lx = js_round(hin_x);
        int hl0 = (ls < 18) ? 18 : ls;
        int hl1 = (le > 30) ? 30 : le;
        if (hl0 < hl1) {
          if (ls < hl0) {
            ins_draw_n(cb, W, CH, lx, dy, DP_FONT_13_5, pal->dim, intro + ls, hl0 - ls);
            char tmp[128];
            int n0 = hl0 - ls;
            if (n0 >= (int)sizeof tmp) n0 = (int)sizeof tmp - 1;
            memcpy(tmp, intro + ls, (size_t)n0);
            tmp[n0] = '\0';
            lx += dp_font_measure(DP_FONT_13_5, tmp);
          }
          ins_draw_n(cb, W, CH, lx, dy, DP_FONT_13_5, gcol, intro + hl0, hl1 - hl0);
          char tmp2[64];
          int n1 = hl1 - hl0;
          if (n1 >= (int)sizeof tmp2) n1 = (int)sizeof tmp2 - 1;
          memcpy(tmp2, intro + hl0, (size_t)n1);
          tmp2[n1] = '\0';
          int lw = dp_font_measure(DP_FONT_13_5, tmp2);
          dp_ui_fill_rect(cb, W, CH, lx, base_y, lw, guide_hov ? 2 : 1, gcol);
          lx += lw;
          if (hl1 < le) {
            ins_draw_n(cb, W, CH, lx, dy, DP_FONT_13_5, pal->dim, intro + hl1, le - hl1);
          }
        } else {
          ins_draw_n(cb, W, CH, lx, dy, DP_FONT_13_5, pal->dim, intro + ls, ln[li]);
        }
      }
    }

    ins_box_px(hin_x, L->mk_copy_y + oy, hin_w, L->mk_copy_h, &x0, &y0, &w0, &h0);
    int copy_hov = point_in_box(hx, hy_ptr, x0, y0, w0, h0);
    int copy_dy = (copy_hov && ui->mouse_down) ? 2 : 0;
    int copy_foc = (focus && ui->keyed && focus->kind == STOP_MK_COPY);
    int copied = (ui->ins_copied_ms > 0u);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0 + copy_dy, w0, h0, pal->hollow,
                           (copy_hov || copied) ? pal->sky : pal->line, 2);
    char prompt[320];
    snprintf(prompt, sizeof prompt, "Set up %s and help me make %s.", DP_CODE_URL, g->title);
    ins_draw_wrapped(cb, W, CH, hin_x + 14.0, L->mk_copy_y + 12.0 + oy + (double)copy_dy, hin_w - 64.0, 21.0,
                     DP_FONT_14, pal->ink, prompt);
    /* the icon fades in and out in 0.15 s (.mk-icon) */
    turn_aim(&ui->copy_icon, copy_hov || copy_foc || copied || ui->input_mode == DP_UI_INPUT_TOUCH,
             DP_TOK_MS_COPY_ICON, ease_linear, 0);
    int icon_a = (int)(255.0 * turn_level(&ui->copy_icon, ui->copy_icon.aim, ease_linear) + 0.5);
    if (icon_a > 0) {
      ins_draw_copy_icon(cb, W, CH, x0 + w0 - 16 - 16, y0 + copy_dy + (h0 - 16) / 2, copied,
                         rgba_with_alpha(pal->blue, (uint8_t)icon_a));
    }

    int ty = js_round(L->mk_talk_y + oy) + ins_line_top(DP_FONT_13_5, 22.0);
    int talk_hov = point_in_box(hx, hy_ptr, js_round(hin_x), js_round(L->mk_talk_y + oy), js_round(L->mk_talk_w), 22);
    ins_draw_link_ex(cb, W, CH, js_round(hin_x), ty, "Talk about it on GitHub", pal->blue, 1, talk_hov, pal);

    /* Progress box */
    ins_box_px(L->box_x, L->prog_y + oy, L->box_w, L->prog_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->prog_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
                 DP_FONT_16, pal->ink, "Progress");
    const dp_proof_version *v0 = (g->version_count > 0u) ? &g->versions[0] : NULL;
    const char *v0_name = (v0 && v0->label[0]) ? v0->label : "C";
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->mk_lang0_y + oy) + ins_line_top(DP_FONT_15, 22.0),
                 DP_FONT_15, pal->blue, v0_name);
    ins_draw_meter(cb, W, CH, L->in_x, L->prog_code_y + oy, L->in_w, "Code ported", 0, 0,
                   v0 ? v0->ported : g->ported, pal, 0);
    int gp0_hov = point_in_box(hx, hy_ptr, js_round(L->in_x), js_round(L->prog_gp_y + oy),
                               js_round(L->in_w), js_round(L->prog_gp_sum_h));
    ins_draw_meter(cb, W, CH, L->in_x, L->prog_gp_y + oy, L->in_w, "Gameplay proven", 1,
                   turn_level(&ui->turn_parts, ui->ins_parts_open, ease_css), v0 ? v0->gameplay : g->gameplay,
                   pal, gp0_hov);
    if (ui->ins_parts_open) {
      (void)ins_parts_content(g, v0, L->in_x, L->prog_gp_y + 36.0 + oy, L->in_w, cb, W, CH, pal,
                              hx, hy_ptr, NULL, 0u, NULL);
    }
    char sum0[256];
    ins_format_parts_summary(v0, g, sum0, sizeof sum0);
    ins_draw_wrapped(cb, W, CH, L->in_x, L->mk_next0_y + oy, L->in_w, 20.0, DP_FONT_13_5, pal->dim, sum0);

    if (g->version_count > 1u) {
      int oty = js_round(L->mk_others_y + oy);
      int others_w = DP_TOK_COL_PAD_NARROW_X + dp_font_measure(DP_FONT_13_5, "Other languages");
      int oth_hov = point_in_box(hx, hy_ptr, js_round(L->in_x), oty, others_w, 32);
      if (oth_hov) {
        dp_ui_blend_rect(cb, W, CH, js_round(L->in_x) - 4, oty + 4, others_w + 8, 24, pal->hover);
      }
      uint32_t oth_col = oth_hov ? pal->ink : pal->blue;
      ins_draw_fold_arrow(cb, W, CH, js_round(L->in_x), oty + 11,
                          turn_level(&ui->turn_others, ui->ins_others_open, ease_glide), 1, oth_col);
      dp_font_draw(cb, W, CH, js_round(L->in_x) + DP_TOK_COL_PAD_NARROW_X, oty + ins_line_top(DP_FONT_13_5, 32.0),
                   DP_FONT_13_5, oth_col, "Other languages");
      if (mk_others_visible(ui)) {
        int o_clip_y0 = js_round(L->mk_others_body_y + oy);
        int o_clip_y1 = js_round(L->mk_others_body_y + L->mk_others_clip_h + oy);
        if (o_clip_y0 < 0) o_clip_y0 = 0;
        if (o_clip_y1 > CH) o_clip_y1 = CH;
        int o_ch = (ui->mk_others_dir != 0) ? (o_clip_y1 - o_clip_y0) : CH;
        uint32_t *ocb = (ui->mk_others_dir != 0) ? (cb + (size_t)o_clip_y0 * (size_t)W) : cb;
        double o_oy = (ui->mk_others_dir != 0) ? (oy - (double)o_clip_y0) : oy;
        int o_in_clip = in_clip && (ui->mk_others_dir == 0 || (hy_ptr >= o_clip_y0 && hy_ptr < o_clip_y1));
        int ohx = o_in_clip ? hx : -10000;
        int ohy = o_in_clip ? (ui->mk_others_dir != 0 ? (hy_ptr - o_clip_y0) : hy_ptr) : -10000;
        if (o_ch > 0) {
          for (uint32_t vi = 1u; vi < g->version_count && vi < DP_PROOF_MAX_VERSIONS; vi++) {
            const dp_proof_version *vv = &g->versions[vi];
            /* each language's lines arrive in turn, its name, its two numbers and the line under them, every
               language at once, and its bars fill after; the line between two languages is the room's, and is
               simply uncovered as the room opens (.mk-lang > *'s --row) */
            double r_alpha[4], r_dy[4], b_scale[4];
            uint8_t ra[4];
            for (uint32_t row = 0u; row < 4u; row++) {
              r_alpha[row] = 1.0;
              r_dy[row] = 0.0;
              b_scale[row] = 1.0;
              if (ui->mk_others_dir == 1) {
                uint32_t ms = ui->mk_others_ms;
                uint32_t d_row = 60u + row * DP_TOK_MS_OTHERS_ROW_STAGGER;
                uint32_t d_bar = DP_TOK_MS_OTHERS_BAR_WAIT + row * DP_TOK_MS_OTHERS_ROW_STAGGER;
                double p_op = (ms > d_row) ? ((double)(ms - d_row) / 380.0) : 0.0;
                if (p_op > 1.0) p_op = 1.0;
                r_alpha[row] = ease_css(p_op);
                double p_tr = (ms > d_row) ? ((double)(ms - d_row) / (double)DP_TOK_MS_OTHERS_OPEN) : 0.0;
                if (p_tr > 1.0) p_tr = 1.0;
                r_dy[row] = (1.0 - ease_glide(p_tr)) * 8.0;
                double p_bar = (ms > d_bar) ? ((double)(ms - d_bar) / (double)DP_TOK_MS_OTHERS_BAR) : 0.0;
                if (p_bar > 1.0) p_bar = 1.0;
                b_scale[row] = ease_glide(p_bar);
              } else if (ui->mk_others_dir == -1) {
                double p_out = (double)ui->mk_others_ms / 200.0;
                if (p_out > 1.0) p_out = 1.0;
                r_alpha[row] = 1.0 - ease_css(p_out);
                r_dy[row] = ease_css(p_out) * 8.0;
                double p_bar = (double)ui->mk_others_ms / 160.0;
                if (p_bar > 1.0) p_bar = 1.0;
                b_scale[row] = 1.0 - ease_css(p_bar);
              }
              ra[row] = (uint8_t)(r_alpha[row] * 255.0 + 0.5);
            }
            if (vi > 1u) {
              ins_box_px(L->in_x, L->mk_olang_y[vi] - 8.0 + o_oy, L->in_w, 2.0, &x0, &y0, &w0, &h0);
              dp_ui_fill_rect(ocb, W, o_ch, x0, y0, w0, 2, pal->line);
            }
            const char *vn = vv->label[0] ? vv->label : vv->language;
            if (ra[0]) {
              dp_font_draw(ocb, W, o_ch, js_round(L->in_x),
                           js_round(L->mk_olang_y[vi] + o_oy + r_dy[0]) + ins_line_top(DP_FONT_15, 22.0),
                           DP_FONT_15, col_with_alpha(pal->blue, ra[0]), vn);
            }
            if (ra[1]) {
              ins_draw_meter_ex(ocb, W, o_ch, L->in_x, L->mk_ocode_y[vi] + o_oy + r_dy[1], L->in_w,
                                "Code ported", 0, 0, vv->ported, pal, b_scale[1], ui->mk_others_dir == 1, ra[1], 0);
            }
            int oopen = (ui->ins_other_parts_mask & (1u << vi)) != 0u;
            double oturn = turn_level(&ui->turn_other_parts[vi], oopen, ease_css);
            if (ra[2]) {
              int ogp_hov = point_in_box(ohx, ohy, js_round(L->in_x),
                                         js_round(L->mk_ogp_y[vi] + o_oy + r_dy[2]), js_round(L->in_w), 36);
              ins_draw_meter_ex(ocb, W, o_ch, L->in_x, L->mk_ogp_y[vi] + o_oy + r_dy[2], L->in_w,
                                "Gameplay proven", 1, oturn, vv->gameplay, pal, b_scale[2],
                                ui->mk_others_dir == 1, ra[2], ogp_hov);
              if (oopen) {
                (void)ins_parts_content(g, vv, L->in_x, L->mk_ogp_y[vi] + 36.0 + o_oy + r_dy[2], L->in_w,
                                        ocb, W, o_ch, pal, ohx, ohy, NULL, 0u, NULL);
              }
            }
            if (ra[3]) {
              char osum[256];
              ins_format_parts_summary(vv, g, osum, sizeof osum);
              ins_draw_wrapped(ocb, W, o_ch, L->in_x, L->mk_onext_y[vi] + o_oy + r_dy[3], L->in_w, 20.0,
                               DP_FONT_13_5, col_with_alpha(pal->dim, ra[3]), osum);
            }
          }
        }
      }
    }

    if (focus && ui->keyed && focus->kind != STOP_MK_PLAY) {
      double fx, fy2, fw2, fh2;
      if (ins_stop_box(ui, L, g, *focus, &fx, &fy2, &fw2, &fh2)) {
        ins_box_px(fx, fy2 + oy, fw2, fh2, &x0, &y0, &w0, &h0);
        dp_ui_draw_outline(cb, W, CH, x0, y0, w0, h0, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
      }
    }
    return;
  }

  if (L->has_extras) {
    ins_box_px(L->box_x, L->ex_y + oy, L->box_w, L->ex_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->ex_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
                 DP_FONT_16, pal->ink, "Extras");
    int sel = ui->extra_sel;
    if (sel < 0 || (uint32_t)sel >= g->extra_count) sel = 0;
    for (uint32_t i = 0u; i < g->extra_count; i++) {
      ins_stop s = { STOP_EXTRA, (int)i, 0 };
      double tx, ty, tw, th;
      ins_stop_box(ui, L, g, s, &tx, &ty, &tw, &th);
      ins_box_px(tx, ty + oy, tw, th, &x0, &y0, &w0, &h0);
      int picked = ((int)i == sel);
      int hov = point_in_box(hx, hy_ptr, x0, y0, w0, h0);
      int tdy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_notched_box(cb, W, CH, x0, y0 + tdy, w0, h0, picked ? pal->sky : pal->hover,
                             picked ? pal->sky : (hov ? pal->sky : pal->line), 2);
      int icon = dp_ui_px_icon_find(g->extras[i].icon);
      uint32_t ink = picked ? DP_TOK_ON_SKY : (hov ? pal->ink : pal->dim);
      if (icon >= 0) {
        dp_ui_draw_px_icon(cb, W, CH, x0 + (w0 - 24) / 2, y0 + tdy + (h0 - 24) / 2, 24, icon, ink);
      } else {
        /* an extra with no icon of the site's shows its first letter */
        char one[2] = { g->extras[i].name[0] ? g->extras[i].name[0] : '?', '\0' };
        int lw = dp_font_measure(DP_FONT_15, one);
        dp_font_draw(cb, W, CH, x0 + (w0 - lw) / 2, y0 + tdy + (h0 - 24) / 2 + ins_line_top(DP_FONT_15, 24), DP_FONT_15, ink, one);
      }
      if (!g->extras[i].available) {
        /* Crisp 8x7 lock glyph at top-right of locked Extra tile */
        dp_ui_draw_pixel_icon(cb, W, CH, x0 + w0 - 11, y0 + tdy + 4, 1, DP_ICON_LOCK,
                              picked ? DP_TOK_ON_SKY : pal->dim);
      } else if (g->extras[i].enabled) {
        /* Crisp 6x6 notched ON dot at top-right of enabled Extra tile */
        uint32_t dot_col = picked ? DP_TOK_ON_SKY : pal->ok;
        dp_ui_fill_rect(cb, W, CH, x0 + w0 - 9, y0 + tdy + 4, 4, 6, dot_col);
        dp_ui_fill_rect(cb, W, CH, x0 + w0 - 10, y0 + tdy + 5, 6, 4, dot_col);
      }
    }
    ins_box_px(L->in_x, L->ex_line_y + oy, L->in_w, 2.0, &x0, &y0, &w0, &h0);
    dp_ui_fill_rect(cb, W, CH, x0, y0, w0, 2, pal->line);

    const dp_catalog_extra *ex = &g->extras[sel];
    double ex_dy = 0.0;
    uint8_t ex_a = 255u;
    if (ui->ex_anim_ms > 0u && ui->motion != DP_MOTION_CALM) {
      double u = 1.0 - (double)ui->ex_anim_ms / (double)MOVE_EXTRA_MS;
      if (u < 0.0) u = 0.0;
      if (u > 1.0) u = 1.0;
      double e = ease_bezier(0.2, 0.9, 0.3, 1.0, u);
      ex_dy = (1.0 - e) * 6.0;
      ex_a = (uint8_t)(e * 255.0 + 0.5);
    }
    double py = L->ex_panel_y + oy + ex_dy;
    double text_w = ins_extra_text_w(L, ex);
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int name_lines = ins_wrap(DP_FONT_15, ex->name, text_w, st, ln);
    ins_draw_wrapped(cb, W, CH, L->in_x, py, text_w, 24.0, DP_FONT_15, col_with_alpha(pal->ink, ex_a), ex->name);
    {
      ins_stop sw = { STOP_SWITCH, 0, 0 };
      double sx = 0.0, sy = 0.0, sww = 0.0, shh = 0.0;
      ins_stop_box(ui, L, g, sw, &sx, &sy, &sww, &shh);
      int sw_x = js_round(sx);
      int sw_y = js_round(sy + oy + ex_dy);
      int sw_hov = ex->available && point_in_box(hx, hy_ptr, sw_x, sw_y, INS_SWITCH_W, INS_SWITCH_H);
      uint32_t sw_id = 0x20000000u | (((uint32_t)ui->selected & 0xFFFFu) << 8) | ((uint32_t)sel & 0xFFu);
      dp_ui_draw_switch_ex(cb, W, CH, sw_x, sw_y, ex->available ? ex->enabled : 0, sw_hov,
                           !ex->available, sw_id, pal);
    }
    py += 24.0 * (name_lines > 0 ? name_lines : 1) + 4.0;
    int text_lines = ins_wrap(DP_FONT_14, ex->description, text_w, st, ln);
    ins_draw_wrapped(cb, W, CH, L->in_x, py, text_w, 22.0, DP_FONT_14, col_with_alpha(pal->dim, ex_a), ex->description);
    py += 22.0 * text_lines;
    const char *needs = ins_extra_needs(ex);
    if (needs[0]) {
      /* .x-needs: an inline-block 2 px over and under its 20 px lines and 8 px beside them, as wide as its words
         or, once they wrap, as the words beside the switch */
      char chip[180];
      snprintf(chip, sizeof chip, "Needs %s", needs);
      int chip_lines = ins_needs_lines(chip, text_w, st, ln);
      double cw = 16.0 + (double)dp_font_measure(DP_FONT_12_5, chip);
      if (cw > text_w) cw = text_w;
      ins_box_px(L->in_x, py + 10.0, cw, 4.0 + 20.0 * chip_lines, &x0, &y0, &w0, &h0);
      dp_ui_fill_rect(cb, W, CH, x0, y0, w0, h0, col_with_alpha(pal->chip, ex_a));
      for (int i = 0; i < chip_lines; i++) {
        ins_draw_n(cb, W, CH, js_round(L->in_x + 8.0), js_round(py + 12.0 + 20.0 * i) + ins_line_top(DP_FONT_12_5, 20.0),
                   DP_FONT_12_5, col_with_alpha(pal->on_chip, ex_a), chip + st[i], ln[i]);
      }
    }
  }

  /* Achievements */
  ins_box_px(L->box_x, L->ach_y + oy, L->box_w, L->ach_h, &x0, &y0, &w0, &h0);
  dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
  double hy = L->ach_head_y + oy;
  dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(hy) + ins_line_top(DP_FONT_16, 22.4), DP_FONT_16, pal->ink,
               "Achievements");
  if (g->achievement_count > 0u) {
    char count[48];
    snprintf(count, sizeof count, "%u / %u", (unsigned)g->achievements_earned, (unsigned)g->achievement_count);
    /* beside the name, its letters standing on the name's line (align-items: baseline) */
    int head_base = ins_line_top(DP_FONT_16, 22.4) + dp_font_baseline(DP_FONT_16);
    int count_base = ins_line_top(DP_FONT_13_5, 20.0) + dp_font_baseline(DP_FONT_13_5);
    int cw = dp_font_measure(DP_FONT_13_5, count);
    dp_font_draw(cb, W, CH, js_round(L->in_x + L->in_w) - cw, js_round(hy + (double)(head_base - count_base)) +
                 ins_line_top(DP_FONT_13_5, 20.0), DP_FONT_13_5, pal->dim, count);
    ins_box_px(L->in_x, L->ach_bar_y + oy, L->in_w, 10.0, &x0, &y0, &w0, &h0);
    dp_ui_fill_rect(cb, W, CH, x0, y0, w0, h0, pal->line);
    double part = (double)g->achievements_earned / (double)g->achievement_count;
    if (part > 1.0) part = 1.0;
    int fill = js_round(L->in_x + L->in_w * part) - x0;
    if (fill > 0) dp_ui_fill_rect(cb, W, CH, x0, y0, fill, h0, pal->blue);

    int earned[INS_MAX_ACH_SLOTS];
    ins_trophy_order(g, earned);
    int tiles = L->ach_shown + (L->ach_more > 0 ? 1 : 0);
    for (int i = 0; i < tiles; i++) {
      double tx = L->in_x + 2.0 + (L->ach_tile + 8.0) * i;
      ins_box_px(tx, L->ach_tiles_y + oy, L->ach_tile, L->ach_tile, &x0, &y0, &w0, &h0);
      int hov = point_in_box(hx, hy_ptr, x0, y0, w0, h0);
      dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->hover, hov ? pal->sky : pal->line, 2);
      if (i < L->ach_shown) {
        int k = L->ach_scale;
        double ix = tx + (L->ach_tile - DP_UI_TROPHY_W * k) / 2.0;
        double iy = L->ach_tiles_y + (L->ach_tile - DP_UI_TROPHY_H * k) / 2.0 + oy;
        dp_ui_draw_trophy(cb, W, CH, js_round(ix), js_round(iy), k, earned[i]);
      } else {
        char more[16];
        snprintf(more, sizeof more, "+%d", L->ach_more);
        int mw = dp_font_measure(DP_FONT_13_5, more);
        /* the words in the middle of the square, on a line as tall as their size (line-height: 1) */
        double line_y = L->ach_tiles_y + (L->ach_tile - 13.5) / 2.0 + oy;
        dp_font_draw(cb, W, CH, js_round(tx + (L->ach_tile - mw) / 2.0), js_round(line_y) + ins_line_top(DP_FONT_13_5, 13.5),
                     DP_FONT_13_5, pal->ink, more);
      }
    }
  } else {
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(hy + 22.4 + 4.0) + ins_line_top(DP_FONT_13_5, 20.0),
                 DP_FONT_13_5, pal->dim, "None yet.");
  }

  /* The game */
  ins_box_px(L->box_x, L->facts_y + oy, L->box_w, L->facts_h, &x0, &y0, &w0, &h0);
  dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
  dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->facts_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
               DP_FONT_16, pal->ink, "The game");
  double dd_w = L->in_x + L->in_w - L->dd_x;
  for (int i = 0; i < L->fact_count; i++) {
    const ins_fact *f = &L->facts[i];
    if (f->href) {
      int lx = js_round(L->in_x);
      int ly = js_round(f->link_y + oy);
      int draw_y = ly + ins_line_top(DP_FONT_13_5, 20.0);
      int fhov = point_in_box(hx, hy_ptr, lx, ly, js_round(f->link_w), 20);
      ins_draw_link_ex(cb, W, CH, lx, draw_y, f->value, pal->blue, f->href[0] != '/', fhov, pal);
      if (f->note) {
        ins_draw_wrapped(cb, W, CH, L->in_x, f->link_y + 20.0 + oy, L->in_w, 20.0, DP_FONT_13_5, pal->dim, f->note);
      }
      continue;
    }
    ins_box_px(L->in_x, f->y + oy, L->in_w, 2.0, &x0, &y0, &w0, &h0);
    dp_ui_fill_rect(cb, W, CH, x0, y0, w0, 2, pal->line);
    double ry = f->y + 2.0 + 8.0 + oy;
    dp_font_draw_clipped(cb, W, CH, js_round(L->in_x), js_round(ry) + ins_line_top(DP_FONT_13_5, 20.0),
                         js_round(13.5 * 7.4), DP_FONT_13_5, pal->dim, f->label);
    if (f->controls) {
      ins_draw_controls(cb, W, CH, js_round(L->dd_x), js_round(ry), f->controls, pal->ink);
    } else {
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int vlines = ins_wrap(DP_FONT_13_5, f->value, dd_w, st, ln);
      ins_draw_wrapped(cb, W, CH, L->dd_x, ry, dd_w, 20.0, DP_FONT_13_5, pal->ink, f->value);
      if (f->note) {
        ins_draw_wrapped(cb, W, CH, L->dd_x, ry + 20.0 * (double)(vlines > 0 ? vlines : 1), dd_w, 20.0,
                         DP_FONT_13_5, pal->dim, f->note);
      }
    }
  }
  for (int i = 0; i < INS_LINKS; i++) {
    double ly = L->links_y + 26.0 * i + oy;
    int lx = js_round(L->in_x);
    int lw = dp_font_measure(DP_FONT_13_5, INS_LINK_LABEL[i]);
    int draw_y = js_round(ly) + ins_line_top(DP_FONT_13_5, 20.0);
    int lhov = point_in_box(hx, hy_ptr, lx, js_round(ly), lw, 20);
    ins_draw_link_ex(cb, W, CH, lx, draw_y, INS_LINK_LABEL[i], pal->blue, 0, lhov, pal);
  }

  /* Progress: Code ported, expandable Gameplay proven + parts, optional Team preview, expandable Built with */
  if (L->has_progress) {
    const dp_proof_version *ver = ins_active_version(ui, g);
    int p_ported = ver ? ver->ported : g->ported;
    int p_gp = ver ? ver->gameplay : g->gameplay;
    ins_box_px(L->box_x, L->prog_y + oy, L->box_w, L->prog_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->prog_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
                 DP_FONT_16, pal->ink, "Progress");
    char p_num[32];
    double p_frac;
    ins_progress_shown(ui, 0, p_ported, p_num, sizeof p_num, &p_frac);
    ins_draw_meter_at(cb, W, CH, L->in_x, L->prog_code_y + oy, L->in_w, "Code ported", 0, 0, p_num, p_frac, pal, 255u, 0);
    ins_progress_shown(ui, 1, p_gp, p_num, sizeof p_num, &p_frac);
    int gp_hov = point_in_box(hx, hy_ptr, js_round(L->in_x), js_round(L->prog_gp_y + oy),
                              js_round(L->in_w), js_round(L->prog_gp_sum_h));
    ins_draw_meter_at(cb, W, CH, L->in_x, L->prog_gp_y + oy, L->in_w, "Gameplay proven", 1,
                      turn_level(&ui->turn_parts, ui->ins_parts_open, ease_css), p_num, p_frac, pal, 255u, gp_hov);
    if (ui->ins_parts_open) {
      (void)ins_parts_content(g, ver, L->in_x, L->prog_gp_y + 36.0 + oy, L->in_w, cb, W, CH, pal,
                              hx, hy_ptr, NULL, 0u, NULL);
    }
    if (g->preview_url[0]) {
      double pry = L->prog_preview_y + oy;
      int prev_hov = point_in_box(hx, hy_ptr, js_round(L->in_x), js_round(pry), js_round(L->prog_preview_w), 20);
      ins_draw_link_ex(cb, W, CH, js_round(L->in_x), js_round(pry) + ins_line_top(DP_FONT_13_5, 20.0),
                       "Team preview", pal->blue, 1, prev_hov, pal);
      char pnote[192];
      snprintf(pnote, sizeof pnote, "Not reviewed yet: play it only if you trust %.64s.", g->lead[0] ? g->lead : "the author");
      ins_draw_wrapped(cb, W, CH, L->in_x, pry + 20.0, L->in_w, 20.0, DP_FONT_13_5, pal->dim, pnote);
    }
    int by = js_round(L->prog_built_y + oy);
    int built_w = DP_TOK_COL_PAD_NARROW_X + dp_font_measure(DP_FONT_13_5, "Built with");
    int built_hov = point_in_box(hx, hy_ptr, js_round(L->in_x), by, built_w, 20);
    if (built_hov) {
      dp_ui_blend_rect(cb, W, CH, js_round(L->in_x) - 4, by - 2, built_w + 8, 24, pal->hover);
    }
    uint32_t bcol = built_hov ? pal->ink : pal->blue;
    ins_draw_fold_arrow(cb, W, CH, js_round(L->in_x) + 2, by + 5,
                        turn_level(&ui->turn_built, ui->ins_built_open, ease_css), 0, bcol);
    dp_font_draw(cb, W, CH, js_round(L->in_x) + DP_TOK_COL_PAD_NARROW_X, by + ins_line_top(DP_FONT_13_5, 20.0),
                 DP_FONT_13_5, bcol, "Built with");
    if (ui->ins_built_open) {
      (void)ins_built_content(g, L->in_x, L->prog_built_y + 20.0 + oy, L->in_w, cb, W, CH, pal,
                              hx, hy_ptr, NULL, NULL, NULL, 0u, NULL);
    }
  }

  /* Advanced: Play it in language picker (InspectCard.astro:175-195) */
  if (L->has_advanced) {
    ins_box_px(L->box_x, L->adv_y + oy, L->box_w, L->adv_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->adv_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
                 DP_FONT_16, pal->ink, "Advanced");
    double sep_y = L->adv_y + 14.0 + 22.4 + 10.0 + oy;
    ins_box_px(L->in_x, sep_y, L->in_w, 2.0, &x0, &y0, &w0, &h0);
    dp_ui_fill_rect(cb, W, CH, x0, y0, w0, 2, pal->line);
    dp_font_draw(cb, W, CH, js_round(L->in_x),
                 js_round(L->adv_seg_y + oy + (L->adv_seg_h - 20.0) / 2.0) + ins_line_top(DP_FONT_15, 20.0),
                 DP_FONT_15, pal->ink, "Play it in");
    int active_lang = (ui->ins_lang_idx >= 0 && (uint32_t)ui->ins_lang_idx < g->version_count) ? ui->ins_lang_idx : 0;
    ins_box_px(L->adv_seg_x, L->adv_seg_y + oy, L->adv_seg_w, L->adv_seg_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    for (uint32_t i = 0u; i < g->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
      int ox0, oy0, ow0, oh0;
      ins_box_px(L->adv_opt_x[i], L->adv_seg_y + oy, L->adv_opt_w[i], L->adv_seg_h, &ox0, &oy0, &ow0, &oh0);
      if (i > 0u) dp_ui_fill_rect(cb, W, CH, ox0 - 2, oy0, 2, oh0, pal->line);
      int picked = ((int)i == active_lang);
      int hov = !picked && point_in_box(hx, hy_ptr, ox0, oy0, ow0, oh0);
      if (picked) dp_ui_fill_rect(cb, W, CH, ox0, oy0, ow0, oh0, pal->sky);
      else if (hov) dp_ui_fill_rect(cb, W, CH, ox0, oy0, ow0, oh0, pal->hover);
      const char *lbl = g->versions[i].label[0] ? g->versions[i].label : g->versions[i].language;
      int lw = dp_font_measure(DP_FONT_13_5, lbl);
      dp_font_draw(cb, W, CH, ox0 + (ow0 - lw) / 2, oy0 + 6 + ins_line_top(DP_FONT_13_5, 20.0),
                   DP_FONT_13_5, picked ? DP_TOK_ON_SKY : (hov ? pal->ink : pal->dim), lbl);
    }
    const char *first_lang = g->versions[0].label[0] ? g->versions[0].label : "C";
    char desc[256];
    snprintf(desc, sizeof desc, "It is written in %s. Play opens the one in %s unless you pick %s.",
             g->version_count == 2u ? "two languages" : "more than one language",
             first_lang, g->version_count == 2u ? "the other" : "another");
    ins_draw_wrapped(cb, W, CH, L->in_x, L->adv_desc_y + oy, L->in_w, 20.0, DP_FONT_13_5, pal->dim, desc);
  }

  /* Credits: Original by, Publisher, Made by (Credits.astro) */
  if (L->has_credits) {
    ins_box_px(L->box_x, L->cred_y + oy, L->box_w, L->cred_h, &x0, &y0, &w0, &h0);
    dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
    dp_font_draw(cb, W, CH, js_round(L->in_x), js_round(L->cred_y + 14.0 + oy) + ins_line_top(DP_FONT_16, 22.4),
                 DP_FONT_16, pal->ink, "Credits");
    for (int i = 0; i < L->cred_count; i++) {
      ins_box_px(L->in_x, L->cred_row_y[i] + oy, L->in_w, 2.0, &x0, &y0, &w0, &h0);
      dp_ui_fill_rect(cb, W, CH, x0, y0, w0, 2, pal->line);
      double ry = L->cred_row_y[i] + 2.0 + 8.0 + oy;
      dp_font_draw_clipped(cb, W, CH, js_round(L->in_x), js_round(ry) + ins_line_top(DP_FONT_13_5, 20.0),
                           js_round(13.5 * 7.4), DP_FONT_13_5, pal->dim, L->cred_label[i]);
      if (L->cred_is_lead[i]) {
        int lead_hov = point_in_box(hx, hy_ptr, js_round(L->dd_x), js_round(ry), js_round(L->cred_lead_w), 20);
        ins_draw_link_ex(cb, W, CH, js_round(L->dd_x), js_round(ry) + ins_line_top(DP_FONT_13_5, 20.0),
                         L->cred_val[i], pal->blue, 0, lead_hov, pal);
      } else {
        ins_draw_wrapped(cb, W, CH, L->dd_x, ry, dd_w, 20.0, DP_FONT_13_5, pal->ink, L->cred_val[i]);
      }
    }
  }

  /* Entry prose body */
  if (L->has_prose) {
    (void)ins_prose_pass(g->body, L->box_x, L->prose_y + oy, L->box_w, cb, W, CH, pal);
  }

  /* focus, once a key or a button has been pressed: 2 wide, 4 outside (:focus-visible) */
  if (focus && ui->keyed && focus->kind != STOP_OWN && focus->kind != STOP_PLAY) {
    double fx, fy2, fw2, fh2;
    if (ins_stop_box(ui, L, g, *focus, &fx, &fy2, &fw2, &fh2)) {
      ins_box_px(fx, fy2 + oy, fw2, fh2, &x0, &y0, &w0, &h0);
      dp_ui_draw_outline(cb, W, CH, x0, y0, w0, h0, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
    }
  }
}

static void draw_inspect_note(
  const ins_layout *L,
  const dp_catalog_ui *ui,
  const dp_theme_palette *pal,
  uint32_t *cb,
  int W,
  int CH,
  double oy
) {
  if (!ui->note[0]) return;
  if (L->mode == INS_PHONE && ui->note_is_error) return;
  int ny = js_round(L->note_y + oy) + ins_line_top(DP_FONT_13_5, 20.0);
  int max_lines = (L->mode == INS_PHONE) ? 2 : 3;
  (void)dp_font_draw_wrapped(cb, W, CH, js_round(L->note_x + 2.0), ny,
                             js_round(L->note_w - 4.0), max_lines, 4,
                             DP_FONT_13_5, ui->note_is_error ? pal->err : pal->dim, ui->note);
}

/* the picture's side: its light, the picture, the box to tick, Play and the note under them */
static void ins_draw_show(dp_catalog_ui *ui, const dp_catalog_game *g, const ins_layout *L,
                          const dp_theme_palette *pal, uint32_t *fb, int W, int clip_y0, int clip_y1,
                          const ins_stop *focus, int parts) {
  uint32_t *cb = fb + (size_t)clip_y0 * (size_t)W;
  int CH = clip_y1 - clip_y0;
  if (CH <= 0) return;
  double oy = (L->scroll_all ? -L->scroll_vis : 0.0) - (double)clip_y0;
  int in_clip = (ui->hover_x >= 0 && ui->hover_y >= clip_y0 && ui->hover_y < clip_y1);
  int hx = in_clip ? ui->hover_x : -10000;
  int hy_ptr = in_clip ? (ui->hover_y - clip_y0) : -10000;
  int x0, y0, w0, h0;

  if (parts & PAGE_HERO) {
  /* its light: from 32% past each side and 48% over and under, fading from the middle (.glow) */
  uint32_t accent = g->has_glow ? g->glow_rgba : pal->sky;
  int max_a = (int)(pal->glow_o * 255.0f + 0.5f);
  draw_glow_halo(ui, cb, W, CH, js_round(L->tile_x + L->tile_s / 2.0), js_round(L->tile_y + L->tile_h / 2.0 + oy),
                 js_round(L->tile_s * 0.82), js_round(L->tile_h * 0.98), accent, max_a, 256);

  ins_box_px(L->tile_x, L->tile_y + oy, L->tile_s, L->tile_h, &x0, &y0, &w0, &h0);
  dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, pal->paper, pal->line, 2);
  int sx, sy, sw, sh;
  ins_box_px(L->tile_x + L->bz, L->tile_y + L->bz + oy, L->tile_s - L->bz * 2.0, L->tile_h - L->bz * 2.0, &sx, &sy, &sw, &sh);
  ui->card_rect_x = x0;
  ui->card_rect_y = y0 + clip_y0;
  ui->card_rect_w = w0;
  ui->card_rect_h = h0;
  ui->show_x = sx;
  ui->show_y = sy + clip_y0;
  ui->show_w = sw;
  ui->show_h = sh;
  dp_ui_fill_rect(cb, W, CH, sx, sy, sw, sh, DP_TOK_ON_SKY);
  if (ui->clip_still.pixels && ui->clip_still_game == ui->selected) {
    /* a picked extra's own still (showExtra()) */
    ins_draw_cover(ui, cb, W, CH, sx, sy, sw, sh, &ui->clip_still);
  } else if (g->preview.frame_count > 0u) {
    uint32_t fi = 0u;
    if (ui->motion == DP_MOTION_FULL && g->preview.frame_count > 1u) {
      uint32_t d = g->preview.frame_delay_ms ? g->preview.frame_delay_ms : 110u;
      fi = (uint32_t)((ui->anim_ms / (uint64_t)d) % (uint64_t)g->preview.frame_count);
    }
    ins_draw_cover(ui, cb, W, CH, sx, sy, sw, sh, &g->preview.frames[fi]);
  } else {
    draw_emblem_screen(cb, W, CH, sx, sy, sw, sh, 255);
  }
  /* the recording the page plays, and the row's it flew in with */
  draw_clips(ui, cb, W, CH, ui->selected, 1, sx, sy, sw, sh, 255, 1);
  }
  if (!(parts & PAGE_GATE)) return;

  if (L->is_make) {
    if (L->mk_can_play) {
      ins_box_px(L->btn_x, L->btn_y + oy, L->btn_w, L->btn_h, &x0, &y0, &w0, &h0);
      int hov = point_in_box(hx, hy_ptr, x0, y0, w0, h0);
      int bdy = (hov && ui->mouse_down) ? 2 : 0;
      dp_ui_draw_notched_box(cb, W, CH, x0, y0 + bdy, w0, h0, hov ? pal->hover : pal->paper,
                             hov ? pal->sky : pal->line, 2);
      const char *go = "\xE2\x96\xB6"; /* ▶ */
      double icon_w = (double)dp_font_measure(L->btn_font, go);
      double label_w = (double)dp_font_measure(L->btn_font, "Play it as it is");
      double cx = L->btn_x + (L->btn_w - (icon_w + L->btn_gap + label_w)) / 2.0;
      double line_y = L->btn_y + (L->btn_h - L->btn_line) / 2.0 + oy + (double)bdy;
      int text_y = js_round(line_y) + ins_line_top(L->btn_font, L->btn_line);
      dp_font_draw(cb, W, CH, js_round(cx), text_y, L->btn_font, pal->ink, go);
      dp_font_draw(cb, W, CH, js_round(cx + icon_w + L->btn_gap), text_y, L->btn_font, pal->ink, "Play it as it is");
      if (focus && ui->keyed && focus->kind == STOP_MK_PLAY) {
        dp_ui_draw_outline(cb, W, CH, x0, y0 + bdy, w0, h0, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
      }
      draw_inspect_note(L, ui, pal, cb, W, CH, oy);
    }
    return;
  }

  /* the box to tick: ticked once the player's own copy is found, as only then can Play start */
  int ready = g->copies_ready;
  int ndx = nudge_shift(ui);
  int own_hov = point_in_box(hx, hy_ptr, js_round(L->check_x), js_round(L->check_y + oy),
                             js_round(L->check_w), js_round(L->check_h));
  int own_dy = (own_hov && ui->mouse_down) ? 1 : 0;
  double bx = L->check_x + (double)ndx;
  double by = L->check_y + (L->check_h - 14.0) / 2.0 + oy + (double)own_dy;
  ins_box_px(bx, by, 14.0, 14.0, &x0, &y0, &w0, &h0);
  /* ticked, it is blue inside a ring of paper 3 wide, in a blue frame (.check input:checked) */
  uint32_t chk_fill = (own_hov && !ready) ? pal->hover : pal->paper;
  uint32_t chk_border = (ready || own_hov) ? pal->blue : pal->faint;
  dp_ui_draw_notched_box(cb, W, CH, x0, y0, w0, h0, chk_fill, chk_border, 2);
  if (ready) dp_ui_fill_rect(cb, W, CH, x0 + 3, y0 + 3, w0 - 6, h0 - 6, pal->blue);
  {
    int st[INS_MAX_LINES], ln[INS_MAX_LINES];
    int lines = ins_wrap(L->check_font, g->own_copy_confirm, L->check_w - 30.0, st, ln);
    double words_h = L->check_line * (lines > 0 ? lines : 1);
    double wy = L->check_y + (L->check_h - words_h) / 2.0 + oy;
    uint32_t lbl_col = own_hov ? pal->blue : pal->ink;
    for (int i = 0; i < lines; i++) {
      ins_draw_n(cb, W, CH, js_round(L->check_x + 30.0 + (double)ndx),
                 js_round(wy + L->check_line * i) + ins_line_top(L->check_font, L->check_line),
                 L->check_font, lbl_col, g->own_copy_confirm + st[i], ln[i]);
    }
  }

  /* Play: locked with its padlock until the box is ticked (pal->dim meets WCAG AA >= 4.5:1 over pal->hover) */
  ins_box_px(L->btn_x, L->btn_y + oy, L->btn_w, L->btn_h, &x0, &y0, &w0, &h0);
  int hov = ready && point_in_box(hx, hy_ptr, x0, y0, w0, h0);
  int pdy = (hov && ui->mouse_down) ? 2 : 0;
  uint32_t bg = !ready ? pal->hover : (hov ? pal->act : pal->sky);
  uint32_t frame = !ready ? pal->line : (hov ? pal->act : pal->sky);
  uint32_t ink = !ready ? pal->dim : (hov ? pal->on_act : DP_TOK_ON_SKY);
  dp_ui_draw_notched_box(cb, W, CH, x0, y0 + pdy, w0, h0, bg, frame, 2);
  const char *go = "\xE2\x96\xB6"; /* ▶ */
  double icon_w = ready ? (double)dp_font_measure(L->btn_font, go) : 16.0;
  double label_w = (double)dp_font_measure(L->btn_font, "Play");
  double cx = L->btn_x + (L->btn_w - (icon_w + L->btn_gap + label_w)) / 2.0;
  double line_y = L->btn_y + (L->btn_h - L->btn_line) / 2.0 + oy + (double)pdy;
  int text_y = js_round(line_y) + ins_line_top(L->btn_font, L->btn_line);
  if (ready) {
    dp_font_draw(cb, W, CH, js_round(cx), text_y, L->btn_font, ink, go);
  } else {
    dp_ui_draw_pixel_icon(cb, W, CH, js_round(cx), js_round(L->btn_y + (L->btn_h - 14.0) / 2.0 + oy + (double)pdy),
                          2, DP_ICON_LOCK, ink);
  }
  dp_font_draw(cb, W, CH, js_round(cx + icon_w + L->btn_gap), text_y, L->btn_font, ink, "Play");

  /* what the launcher has to say about the game, in the note's line under Play (.gate-note) */
  draw_inspect_note(L, ui, pal, cb, W, CH, oy);

  if (focus && ui->keyed && (focus->kind == STOP_OWN || focus->kind == STOP_PLAY)) {
    double fx, fy2, fw2, fh2;
    if (ins_stop_box(ui, L, g, *focus, &fx, &fy2, &fw2, &fh2)) {
      ins_box_px(fx, fy2 + oy, fw2, fh2, &x0, &y0, &w0, &h0);
      dp_ui_draw_outline(cb, W, CH, x0, y0, w0, h0, DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
    }
  }
}

/* Subtle 4px right-edge scroll thumb that fades out cleanly after 900 ms idle */
static void ins_draw_scroll_thumb(
  uint32_t *fb,
  int W,
  int H,
  int track_x,
  int track_y0,
  int track_y1,
  double scroll_vis,
  int max_scroll,
  uint32_t thumb_ms,
  dp_motion_pref motion,
  const dp_theme_palette *pal
) {
  if (max_scroll <= 0 || thumb_ms == 0u || track_y1 - track_y0 < 28) return;
  double fade = (motion == DP_MOTION_CALM || thumb_ms >= 250u) ? 1.0 : ((double)thumb_ms / 250.0);
  int alpha = js_round(135.0 * fade);
  if (alpha <= 0) return;
  int track_h = track_y1 - track_y0;
  double content_h = (double)track_h + (double)max_scroll;
  int thumb_h = js_round((double)track_h * ((double)track_h / content_h));
  if (thumb_h < 24) thumb_h = 24;
  if (thumb_h > track_h) thumb_h = track_h;
  double ratio = ins_clamp(scroll_vis / (double)max_scroll, 0.0, 1.0);
  int thumb_y = track_y0 + js_round((double)(track_h - thumb_h) * ratio);
  dp_ui_blend_rect(fb, W, H, track_x, thumb_y, 4, thumb_h, rgba_with_alpha(pal->dim, (uint8_t)alpha));
}

static void render_inspect_view(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const catalog_layout *lay,
  const dp_theme_palette *pal,
  uint32_t *fb,
  int parts,             /* which of its parts to draw */
  const slot_box *from,  /* its card in the row, when its picture is on its way from or to it */
  double flown           /* and how far along that way it is, 0 at the card and 1 in its place */
) {
  const dp_catalog_game *g = &cat->games[ui->selected];
  ins_layout L;
  ins_compute(ui, g, lay, &L);
  ui->ins_scroll = L.scroll;
  if (ui->ins_scroll_vis > (double)L.max_scroll) ui->ins_scroll_vis = (double)L.max_scroll;
  if (ui->ins_scroll_vis < 0.0) ui->ins_scroll_vis = 0.0;
  ins_stop stops[INS_MAX_STOPS];
  int nstops = ins_stops(ui, g, stops);
  if (ui->detail_item < 0) ui->detail_item = 0;
  if (ui->detail_item >= nstops) ui->detail_item = nstops - 1;
  const ins_stop *focus = &stops[ui->detail_item];

  int W = lay->w;
  int view_y0 = js_round(L.view_y);
  int view_y1 = js_round(L.view_y + L.view_h);

  /* the picture in flight keeps its shape and is as wide as its card when it leaves it, its middle going
     from the card's to its own (startShow()'s translate and scale) */
  ins_layout F = L;
  if (from && L.tile_s > 0.0) {
    double sc = L.scroll_all ? L.scroll_vis : 0.0;
    double k0 = (double)from->w / L.tile_s;
    double k = k0 + (1.0 - k0) * flown;
    double fcx = (double)from->x + (double)from->w / 2.0, fcy = (double)from->y + (double)from->h / 2.0 + sc;
    double pcx = L.tile_x + L.tile_s / 2.0, pcy = L.tile_y + L.tile_h / 2.0;
    F.tile_s = L.tile_s * k;
    F.tile_h = L.tile_h * k;
    F.bz = L.bz * k;
    F.tile_x = fcx + (pcx - fcx) * flown - F.tile_s / 2.0;
    F.tile_y = fcy + (pcy - fcy) * flown - F.tile_h / 2.0;
  }

  if (L.scroll_all) {
    if (parts & PAGE_HERO) ins_draw_show(ui, g, &F, pal, fb, W, from ? 0 : view_y0, from ? lay->h : view_y1, focus, PAGE_HERO);
    if (parts & PAGE_GATE) ins_draw_show(ui, g, &L, pal, fb, W, view_y0, view_y1, focus, PAGE_GATE);
    if (parts & PAGE_WORDS) {
      ins_draw_words(ui, g, &L, pal, fb, W, view_y0, view_y1, focus);
      ins_draw_scroll_thumb(fb, W, lay->h, W - 6, view_y0 + 8, view_y1 - 8,
                            L.scroll_vis, L.max_scroll, ui->ins_scroll_thumb_ms, ui->motion, pal);
    }
    return;
  }

  if (parts & PAGE_HERO) ins_draw_show(ui, g, &F, pal, fb, W, 0, lay->h, focus, PAGE_HERO);
  if (parts & PAGE_GATE) ins_draw_show(ui, g, &L, pal, fb, W, 0, lay->h, focus, PAGE_GATE);
  if (!(parts & PAGE_WORDS)) return;

  /* the words scroll in their own box, faded at top only when scrolled down and at bottom only when more lies below */
  int tx0 = js_round(L.text_x), tx1 = js_round(L.text_x + L.text_w);
  if (tx0 < 0) tx0 = 0;
  if (tx1 > W) tx1 = W;
  int ft = (L.scroll_vis > 0.5) ? js_round(L.fade_top) : 0;
  int fbm = (L.max_scroll > 0 && L.scroll_vis < (double)L.max_scroll - 0.5) ? js_round(L.fade_bottom) : 0;
  int ty0 = js_round(L.text_y), ty1 = js_round(L.text_y + L.text_h);
  if (ty0 < 0) ty0 = 0;
  if (ty1 > lay->h) ty1 = lay->h;
  int cols = tx1 - tx0;
  int rows = ty1 - ty0;
  if (cols > 0 && rows > 0 && (ft > 0 || fbm > 0)) {
    dp_ui_fade_capture(&ui->ins_fade_buf, fb, W, lay->h, tx0, ty0, cols, rows, ft, fbm);
  }
  ins_draw_words(ui, g, &L, pal, fb, W, ty0, ty1, focus);
  if (cols > 0 && rows > 0 && (ft > 0 || fbm > 0)) {
    dp_ui_fade_apply(&ui->ins_fade_buf, fb, W, lay->h, tx0, ty0, cols, rows, ft, fbm);
  }
  ins_draw_scroll_thumb(fb, W, lay->h, tx1 - 4, ty0 + 8, ty1 - 8,
                        L.scroll_vis, L.max_scroll, ui->ins_scroll_thumb_ms, ui->motion, pal);
}

void dp_catalog_ui_init(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->cat = cat;
  ui->cam_dur = MOVE_ROW_MS;
  ui->ins_reveal_scroll = -1;
  ui->glow_old = -1;
  ui->lift_old = -1;
  ui->inside_aim = -1;
  ui->glow_ms = MOVE_GLOW_WAIT_MS + MOVE_GLOW_MS; /* the first card's light is already on */
  ui->prev_mouse_x = -1;
  ui->prev_mouse_y = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->last_sound = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
  ui->motion = DP_MOTION_FULL;
  ui->logo_pose = DP_LOGO_POSE_LEAP;
  ui->logo_colour = DP_LOGO_COLOUR_DEEP;
  ui->canvas_w = DP_CATALOG_WIDTH;
  ui->canvas_h = DP_CATALOG_HEIGHT;
  ui->card_rect_x = (DP_CATALOG_WIDTH - 196) / 2;
  ui->card_rect_y = 64;
  ui->card_rect_w = 196;
  ui->card_rect_h = 126;
  ui->clip_now.game = ui->clip_old.game = ui->clip_held.game = -1;
  ui->clip_want_game = -1;
  ui->clip_still_game = -1;
  ui->clip_page_extra = -1;
  ui->ins_last_left_stop = -1;
  ui->ins_last_right_stop = -1;
  ui->ins_labels_from = 1.0;
  dp_osk_ui_init(&ui->osk);
  clamp_state(ui, cat);
}

void dp_catalog_ui_ensure_labels_bg(dp_catalog_ui *ui) {
  if (!ui) return;
  ui->managed_allocs = 1;
  if (!ui->labels_bg) {
    ui->labels_bg = dp_labels_bg_create();
  }
}

void dp_catalog_ui_set_quit_confirm(dp_catalog_ui *ui, int enabled) {
  if (!ui) return;
  ui->interactive_quit_confirm = enabled ? 1 : 0;
  if (!ui->interactive_quit_confirm) {
    ui->quit_confirm_open = 0;
    ui->quit_confirm_focus = 0;
  }
}

void dp_catalog_ui_free(dp_catalog_ui *ui) {
  if (!ui) return;
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  scaled_forget();
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap_px = 0;
  free(ui->page_a);
  free(ui->page_s);
  ui->page_a = ui->page_s = NULL;
  ui->page_cap_px = 0;
  dp_ui_fade_buf_free(&ui->ins_fade_buf);
  dp_ui_fade_buf_free(&ui->np_fade_buf);
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_labels_bg_destroy(ui->labels_bg);
  ui->labels_bg = NULL;
  ui->managed_allocs = 0;
  dp_catalog_ui_clips_off(ui);
  dp_media_frame_free(&ui->clip_still);
  memset(&ui->clip_still, 0, sizeof ui->clip_still);
  free(ui->game_meta);
  ui->game_meta = NULL;
  ui->game_meta_count = 0;
  ui->game_meta_cap = 0;
}

void dp_catalog_ui_set_game_meta(dp_catalog_ui *ui, const dp_catalog_game_meta *items, int count) {
  if (!ui) return;
  if (!items || count <= 0) {
    ui->game_meta_count = 0;
  } else {
    if (count > ui->game_meta_cap) {
      dp_catalog_game_meta *nb = (dp_catalog_game_meta *)realloc(ui->game_meta, (size_t)count * sizeof(*nb));
      if (!nb) return;
      ui->game_meta = nb;
      ui->game_meta_cap = count;
    }
    memcpy(ui->game_meta, items, (size_t)count * sizeof(*items));
    ui->game_meta_count = count;
  }
  sync_shelf_defaults(ui, ui->cat);
  if (ui->cat) clamp_state(ui, ui->cat);
}

void dp_catalog_ui_set_updates_badge(dp_catalog_ui *ui, int count) {
  if (!ui) return;
  ui->updates_available = (count > 0) ? count : 0;
}

void dp_catalog_ui_set_updates_available(dp_catalog_ui *ui, int count) {
  dp_catalog_ui_set_updates_badge(ui, count);
}

void dp_catalog_ui_set_async_loading(dp_catalog_ui *ui, int loading, int loaded_count) {
  if (!ui) return;
  ui->async_loading = loading ? 1 : 0;
  ui->async_loaded_count = loaded_count > 0 ? loaded_count : 0;
}

void dp_catalog_ui_set_async_video(dp_catalog_ui *ui, int enabled) {
  if (!ui) return;
  ui->async_video_enabled = enabled ? 1 : 0;
}

void dp_catalog_ui_set_wall_time_ms(dp_catalog_ui *ui, uint64_t now_ms) {
  if (!ui) return;
  ui->now_ms = now_ms;
}

void dp_catalog_ui_set_grid_mode(dp_catalog_ui *ui, int enabled) {
  if (!ui) return;
  int want = enabled ? 1 : 0;
  if (ui->grid_mode == want) return;
  ui->grid_mode = want;
  ui->grid_scroll = 0;
  ui->grid_scroll_vis = 0.0;
  ui->grid_scroll_thumb_ms = 0u;
}

void dp_catalog_ui_set_shelf(dp_catalog_ui *ui, dp_catalog_shelf shelf) {
  if (!ui) return;
  if (shelf < DP_CATALOG_SHELF_SYSTEMS || shelf > DP_CATALOG_SHELF_FAVORITES) return;
  ui->shelf = shelf;
  ui->shelf_user_picked = 1;
  ui->in_system_view = 0;
  ui->filter_console[0] = '\0';
  ui->filter_idx = 0;
  ui->grid_scroll = 0;
  ui->grid_scroll_vis = 0.0;
  ui->grid_scroll_thumb_ms = 0u;
  if (ui->cat) clamp_state(ui, ui->cat);
}

void dp_catalog_ui_set_size(dp_catalog_ui *ui, int width, int height) {
  if (!ui) return;
  if (width < 320) width = 320;
  if (width > 3840) width = 3840;
  if (height < 240) height = 240;
  if (height > 2160) height = 2160;
  ui->managed_allocs = 1;
  if (ui->canvas_w == width && ui->canvas_h == height && (ui->dyn_pixels || (width == DP_CATALOG_WIDTH && height == DP_CATALOG_HEIGHT))) {
    return;
  }
  size_t need = (size_t)width * (size_t)height;
  if (width == DP_CATALOG_WIDTH && height == DP_CATALOG_HEIGHT && !ui->dyn_pixels) {
    ui->canvas_w = width;
    ui->canvas_h = height;
    return;
  }
  if ((int)need > ui->dyn_cap_px) {
    dp_canvas_close(ui->dyn_pixels);
    uint32_t *nbuf = (uint32_t *)realloc(ui->dyn_pixels, need * sizeof(uint32_t));
    if (!nbuf) return;
    ui->dyn_pixels = nbuf;
    ui->dyn_cap_px = (int)need;
  }
  ui->canvas_w = width;
  ui->canvas_h = height;
}

void dp_catalog_ui_set_status(dp_catalog_ui *ui, int sound_on, int pad_connected) {
  if (!ui) return;
  ui->sound_on = sound_on ? 1 : 0;
  ui->pad_connected = pad_connected ? 1 : 0;
}

void dp_catalog_ui_set_input_mode(dp_catalog_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
  sync_osk_state(ui);
}

void dp_catalog_ui_set_theme(dp_catalog_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_catalog_ui_set_look(
  dp_catalog_ui *ui,
  dp_motion_pref motion,
  int early_dreamports,
  dp_logo_pose pose,
  dp_logo_colour colour
) {
  if (!ui) return;
  ui->motion = motion;
  ui->early_dreamports = early_dreamports ? 1 : 0;
  ui->logo_pose = pose;
  ui->logo_colour = colour;
  if (ui->motion == DP_MOTION_CALM) {
    ui->tab_anim_offset = 0.0f;
  }
}

/* The still a game's page shows under its recording (showExtra() and ownStill()): its own, or a picked extra's. */
static void clip_still_set(dp_catalog_ui *ui, const dp_catalog *cat, int game, const char *name) {
  const dp_catalog_game *g = &cat->games[game];
  if (!name || !name[0] || strcmp(name, g->still) == 0) name = ""; /* its own, which its card has already */
  if (strcmp(ui->clip_still_name, name) == 0 && ui->clip_still_game == game) return;
  dp_media_frame_free(&ui->clip_still);
  memset(&ui->clip_still, 0, sizeof ui->clip_still);
  snprintf(ui->clip_still_name, sizeof ui->clip_still_name, "%s", name);
  ui->clip_still_game = game;
  char path[DP_CATALOG_PATH_MAX];
  if (name[0] && dp_catalog_media_path(cat, name, "", path, sizeof path)) {
    if (!dp_media_load_image_file(path, &ui->clip_still, NULL, 0u)) memset(&ui->clip_still, 0, sizeof ui->clip_still);
  }
}

/* the extra a page shows, and the recording it plays: the picked extra's, or the game's own (InspectCard.astro) */
static int page_extra_of(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  if (!g->extra_count) return -1;
  return (ui->extra_sel >= 0 && (uint32_t)ui->extra_sel < g->extra_count) ? ui->extra_sel : 0;
}

/* Which screen should be playing and what, as wakeRow(), startShow() and showExtra() decide: the chosen game's card
   in the row, once the row is at rest and no page is open, or the open page's picture; nothing with calm motion. */
static void clips_want(dp_catalog_ui *ui, const dp_catalog *cat, int *game, int *page, const char **name) {
  *game = -1;
  *page = 0;
  *name = "";
  if (!cat || ui->selected < 0 || (uint32_t)ui->selected >= cat->count) return;
  const dp_catalog_game *g = &cat->games[ui->selected];
  if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
    if (ui->motion == DP_MOTION_CALM || !ui->clip_page_name[0]) return;
    *game = ui->selected;
    *page = 1;
    *name = ui->clip_page_name;
    return;
  }
  if (ui->motion == DP_MOTION_CALM || ui->page_phase != 0 || !g->clip[0]) return;
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  if (is_at_systems_level(ui, cat, systems, &sys_count)) return;
  int vpos = -1;
  if (count_visible_games(ui, cat, ui->selected, &vpos) <= 0 || vpos < 0) return;
  *game = ui->selected;
  *name = g->clip;
}

static void clips_tick(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t dt_ms) {
  int game_was = ui->clip_now.game, page_was = ui->clip_now.page, playing = clip_active(&ui->clip_now);
  char name_was[sizeof ui->clip_now.name];
  memcpy(name_was, ui->clip_now.name, sizeof name_was);
  clip_step(&ui->clip_now, dt_ms);
  if (playing && !clip_active(&ui->clip_now)) {
    /* decoded off this thread, a recording this launcher can't play is only found out now: its still stays */
    clip_free(&ui->clip_held);
    ui->clip_want_game = game_was;
    ui->clip_want_page = page_was;
    snprintf(ui->clip_want_name, sizeof ui->clip_want_name, "%s", name_was);
    ui->clip_wait_ms = CLIP_NONE;
  }
  clip_step(&ui->clip_old, dt_ms);
  clip_step(&ui->clip_held, dt_ms);
  if (!cat || !cat->count) return;
  /* the first look: the menu is ready, and a game chosen as it opens wakes a little later than after a move */
  int first = !ui->clip_ready;
  ui->clip_ready = 1;

  int calm = (ui->motion == DP_MOTION_CALM);
  int opened = ui->page_phase == 1 && ui->clip_page_was != 1;
  int closed = ui->pane != DP_CATALOG_VIEW_INSPECT && ui->clip_page_was == 1;
  if (ui->page_phase == 1 || ui->pane == DP_CATALOG_VIEW_INSPECT) ui->clip_page_was = 1;
  else ui->clip_page_was = 0;

  /* a page opening: it plays the first extra's recording, over the game's own still, or with calm motion over that
     extra's still (resetExtras()) */
  if (opened && ui->selected >= 0 && (uint32_t)ui->selected < cat->count) {
    const dp_catalog_game *g = &cat->games[ui->selected];
    int x = g->extra_count ? 0 : -1;
    snprintf(ui->clip_page_name, sizeof ui->clip_page_name, "%s", x >= 0 ? g->extras[x].clip : g->clip);
    ui->clip_page_extra = x;
    clip_still_set(ui, cat, ui->selected, calm && x >= 0 ? g->extras[x].still : "");
  } else if (ui->pane == DP_CATALOG_VIEW_INSPECT && ui->selected >= 0 && (uint32_t)ui->selected < cat->count) {
    /* another extra picked: always update its still (even if both extras have empty clip "") and swap recording */
    const dp_catalog_game *g = &cat->games[ui->selected];
    int x = page_extra_of(ui, g);
    if (x != ui->clip_page_extra) {
      ui->clip_page_extra = x;
      const char *base = x >= 0 ? g->extras[x].clip : g->clip;
      if (strcmp(base, ui->clip_page_name) != 0) {
        snprintf(ui->clip_page_name, sizeof ui->clip_page_name, "%s", base);
      }
      clip_still_set(ui, cat, ui->selected, x >= 0 ? g->extras[x].still : "");
    }
  }
  if (closed) {
    /* the picture flies back with the game's own still, and what the page played leaves as it lifts off
       (closeView(): endFlight(), stop(showScr), ownStill()) */
    clip_free(&ui->clip_held);
    if (clip_active(&ui->clip_now) && ui->clip_now.page) {
      clip_sleep(&ui->clip_now, CLIP_LIFT_MS);
      clip_move(&ui->clip_old, &ui->clip_now);
    }
    if (!calm) clip_still_set(ui, cat, ui->clip_still_game >= 0 ? ui->clip_still_game : 0, "");
    ui->clip_want_game = -1;
  }

  int game, page;
  const char *name;
  clips_want(ui, cat, &game, &page, &name);
  int landed = ui->page_phase != 1 || ui->page_ms >= PAGE_HERO_IN_MS;

  /* the row's recording, carried with the picture, stops where it lands, and goes once the page's has woken */
  if (clip_active(&ui->clip_held) && landed) ui->clip_held.frozen = 1;

  if (game < 0) {
    if (clip_active(&ui->clip_now)) {
      clip_sleep(&ui->clip_now, ui->clip_now.page ? CLIP_LIFT_MS : CLIP_FADE_MS);
      clip_move(&ui->clip_old, &ui->clip_now);
    }
    ui->clip_want_game = -1;
    return;
  }

  if (clip_is(&ui->clip_now, game, page, name)) {
    ui->clip_want_game = -1;
    /* defer clip_wake until frame 0 is actually decoded so scanline never sweeps over a static still */
    if (!ui->clip_now.awake && !ui->clip_now.asleep_ms && (!page || landed) &&
        clip_has_frame(&ui->clip_now)) {
      clip_wake(&ui->clip_now, page ? 1 : ui->clip_want_scan);
      if (page) clip_sleep(&ui->clip_held, 0u);
    }
    return;
  }

  if (opened && page) {
    /* sleepRow(keep): the row's recording goes on playing on the picture flying to the page, and the page's own
       starts now, to wake once it has landed (startShow()) */
    if (clip_active(&ui->clip_now) && !ui->clip_now.page && ui->clip_now.game == game && ui->clip_now.awake) {
      clip_move(&ui->clip_held, &ui->clip_now);
    } else if (clip_active(&ui->clip_now)) {
      clip_sleep(&ui->clip_now, CLIP_FADE_MS);
      clip_move(&ui->clip_old, &ui->clip_now);
    }
    if (!clip_open(ui, cat, &ui->clip_now, game, page, name)) clip_free(&ui->clip_held);
    ui->clip_want_game = -1;
    return;
  }

  if (ui->clip_want_game != game || ui->clip_want_page != page || strcmp(ui->clip_want_name, name) != 0) {
    /* what showed fades out (stop()), and the new one wakes after its wait */
    if (clip_active(&ui->clip_now)) {
      clip_sleep(&ui->clip_now, ui->clip_now.page ? CLIP_LIFT_MS : CLIP_FADE_MS);
      clip_move(&ui->clip_old, &ui->clip_now);
    }
    ui->clip_want_game = game;
    ui->clip_want_page = page;
    snprintf(ui->clip_want_name, sizeof ui->clip_want_name, "%s", name);
    ui->clip_want_scan = !page;
    ui->clip_wait_ms = page ? CLIP_EXTRA_MS
      : (first ? CLIP_FIRST_WAKE_MS : (ui->drag_active ? CLIP_DRAG_WAKE_MS : CLIP_WAKE_MS));
    return;
  }
  if (ui->clip_wait_ms == CLIP_NONE) return;
  if (ui->clip_wait_ms > dt_ms) {
    ui->clip_wait_ms -= dt_ms;
    return;
  }
  if (clip_open(ui, cat, &ui->clip_now, game, page, name)) {
    ui->clip_want_game = -1;
    if (clip_has_frame(&ui->clip_now)) {
      clip_wake(&ui->clip_now, ui->clip_want_scan);
      if (page) clip_sleep(&ui->clip_held, 0u);
    }
  } else {
    ui->clip_wait_ms = CLIP_NONE; /* a recording this launcher can't play: its still stays */
  }
}

void dp_catalog_ui_clips_off(dp_catalog_ui *ui) {
  if (!ui) return;
  clip_free(&ui->clip_now);
  clip_free(&ui->clip_old);
  clip_free(&ui->clip_held);
  ui->clip_want_game = -1;
}

static void render_scene(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t *fb, int W, int H, int parts, int hide_game);

int dp_catalog_ui_render_bare(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t *dst, int w, int h) {
  if (!ui || !dst || !ui->managed_allocs || ui->page_phase != 0) return 0;
  int W = 0, H = 0;
  canvas_dims(ui, NULL, &W, &H);
  if (W != w || H != h) return 0;
  ui->labels_hidden = 1;
  render_scene(ui, cat, dst, W, H, PAGE_ALL, -1);
  ui->labels_hidden = 0;
  return 1;
}

void dp_catalog_ui_labels_back(dp_catalog_ui *ui, dp_motion_pref motion, double from, uint32_t ms) {
  if (!ui) return;
  ui->labels_back_motion = motion;
  ui->labels_back_from = from;
  ui->labels_back_ms = ms;
  ui->labels_back_on = ms < dp_ui_labels_close_ms(motion);
}

int dp_catalog_ui_is_animating(const dp_catalog_ui *ui) {
  if (!ui) return 0;
  if (ui->page_phase != 0 || ui->swap_phase != 0 || ui->labels_back_on) return 1;
  if (ui->tab_anim_offset != 0.0f) return 1;
  if (fabsf(ui->cam_x - ui->cam_to) > 0.01f) return 1;
  if (ui->grab_ms > 0u || ui->bump_ms > 0u || ui->shake_ms > 0u || ui->nudge_ms > 0u) return 1;
  if (ui->ex_anim_ms > 0u || ui->np_ms > 0u || ui->lift_ms > 0u || ui->inside_ms > 0u) return 1;
  if (ui->glow_ms < MOVE_GLOW_WAIT_MS + MOVE_GLOW_MS || ui->glow_old >= 0) return 1;
  if (ui->ins_copied_ms > 0u || ui->note_ms > 0u || ui->ins_scroll_thumb_ms > 0u) return 1;
  if (ui->lang_glide_ms > 0u || ui->mk_others_dir != 0 || ui->hover_anim_ms > 0u) return 1;
  if (ui->turn_parts.ms > 0u || ui->turn_built.ms > 0u || ui->turn_others.ms > 0u || ui->copy_icon.ms > 0u) return 1;
  for (uint32_t i = 0u; i < DP_PROOF_MAX_VERSIONS; i++) {
    if (ui->turn_other_parts[i].ms > 0u) return 1;
  }
  if (ui->tab_ink[0].ms > 0u || ui->tab_ink[1].ms > 0u ||
      ui->shoulder_ms[0] > 0u || ui->shoulder_ms[1] > 0u ||
      ui->shoulder[0].ms > 0u || ui->shoulder[1].ms > 0u) {
    return 1;
  }
  if (ui->pane == DP_CATALOG_VIEW_INSPECT && fabs(ui->ins_scroll_vis - (double)ui->ins_scroll) > 0.5) return 1;
  if (ui->pane == DP_CATALOG_VIEW_ROW && ui->grid_mode &&
      (fabs(ui->grid_scroll_vis - (double)ui->grid_scroll) > 0.5 || ui->grid_scroll_thumb_ms > 0u)) {
    return 1;
  }
  if (dp_osk_ui_is_animating(&ui->osk)) return 1;
  if (clip_active(&ui->clip_now) || clip_active(&ui->clip_old) || clip_active(&ui->clip_held) ||
      (ui->clip_want_game >= 0 && ui->clip_wait_ms != CLIP_NONE)) {
    return 1;
  }
  if (ui->drag_active) return 1;
  if (ui->search_active && !ui->search_in_results && ui->motion != DP_MOTION_CALM) return 1;
  if (ui->motion == DP_MOTION_FULL) {
    /* On the Catalog row in Full motion, drifting labels and the breathing corner cursor stay alive */
    if (ui->pane == DP_CATALOG_VIEW_ROW) return 1;
    /* On Inspect, only multi-frame preview clips need ticking when settled (labels have faded out) */
    if (ui->cat && ui->selected >= 0 && (uint32_t)ui->selected < ui->cat->count &&
        ui->cat->games[ui->selected].preview.frame_count > 1u) {
      return 1;
    }
  }
  return 0;
}

void dp_catalog_ui_tick(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t dt_ms) {
  if (!ui) return;
  if (cat) ui->cat = cat;
  ui->anim_ms += (uint64_t)dt_ms;
  dp_osk_ui_tick(&ui->osk, dt_ms);
  if (ui->hover_anim_ms > 0u) {
    ui->hover_anim_ms = (dt_ms >= ui->hover_anim_ms) ? 0u : (ui->hover_anim_ms - dt_ms);
  }
  if (ui->labels_back_on) {
    ui->labels_back_ms += dt_ms;
    if (ui->labels_back_ms >= dp_ui_labels_close_ms(ui->labels_back_motion)) ui->labels_back_on = 0;
  }
  if (ui->ins_copied_ms > 0u) {
    ui->ins_copied_ms = (dt_ms >= ui->ins_copied_ms) ? 0u : (ui->ins_copied_ms - dt_ms);
  }
  if (ui->note[0] && ui->note_ms > 0u) {
    if (dt_ms >= ui->note_ms) {
      ui->note[0] = '\0';
      ui->note_ms = 0u;
    } else {
      ui->note_ms -= dt_ms;
    }
  }
  if (ui->tab_anim_offset != 0.0f) {
    if (ui->motion == DP_MOTION_CALM) {
      ui->tab_anim_offset = 0.0f;
    } else {
      /* the ring glides to the next tab in 400 ms on the site's curve */
      ui->tab_ms += dt_ms;
      ui->tab_anim_offset = ui->tab_ms >= MOVE_TAB_MS
        ? 0.0f : ui->tab_dir * (float)(1.0 - ease_glide((double)ui->tab_ms / (double)MOVE_TAB_MS));
    }
  }

  /* a game's page opened or closed since the last look: its parts start on their way in, or out from wherever
     they are, the labels wall fades smoothly out/back via dp_ui_labels_{open,close}_level, and the menu fades */
  {
    int open = (ui->pane == DP_CATALOG_VIEW_INSPECT);
    int calm = (ui->motion == DP_MOTION_CALM);
    if (open != ui->page_was) {
      if (open) {
        ui->ins_labels_from = ui->labels_back_on
          ? dp_ui_labels_close_level(ui->labels_back_ms, ui->labels_back_motion, ui->labels_back_from)
          : 1.0;
        ui->labels_back_on = 0;
      } else {
        double from = (ui->page_phase == 1)
          ? (ui->ins_labels_from > 0.0 ? ui->ins_labels_from : 1.0) * dp_ui_labels_open_level(ui->page_ms)
          : 0.0;
        dp_catalog_ui_labels_back(ui, ui->motion, from, 0u);
        ui->page_open_ms = ui->page_phase == 1 ? ui->page_ms : PAGE_OPEN_ALL_MS;
      }
      ui->page_phase = open ? 1 : 2;
      ui->page_ms = 0u;
      ui->page_was = open;
    } else if (ui->page_phase != 0) {
      ui->page_ms += dt_ms;
    }
    if (open) {
      ui->page_game = ui->selected;
      ui->page_item = ui->detail_item;
      ui->page_extra = ui->extra_sel;
      ui->page_scroll = ui->ins_scroll;
      ui->page_is_make = ui->ins_is_make;
    }
    float want = open ? 0.0f : 1.0f;
    if (calm) {
      if (ui->page_phase == 2 && ui->page_ms < PAGE_CALM_ROW_MS) want = 0.0f;
      ui->menu_level = want;
    } else if (!ui->menu_ready) {
      ui->menu_level = want;
    } else {
      float step = (float)dt_ms / (float)PAGE_MENU_MS;
      if (ui->menu_level < want) ui->menu_level = ui->menu_level + step > want ? want : ui->menu_level + step;
      else if (ui->menu_level > want) ui->menu_level = ui->menu_level - step < want ? want : ui->menu_level - step;
    }
    ui->menu_ready = 1;
    if (ui->page_phase == 1 && ui->page_ms >= (calm ? PAGE_CALM_IN_MS : PAGE_OPEN_ALL_MS)) ui->page_phase = 0;
    if (ui->page_phase == 2 && ui->page_ms >= (calm ? PAGE_CALM_OUT_MS : PAGE_HERO_OUT_MS) && ui->menu_level >= 1.0f) {
      ui->page_phase = 0;
    }
    if (ui->page_phase == 0 && (ui->page_a || ui->page_s)) {
      free(ui->page_a);
      free(ui->page_s);
      ui->page_a = ui->page_s = NULL;
      ui->page_cap_px = 0;
    }
  }

  /* the chosen screen's recording */
  clips_tick(ui, cat, dt_ms);

  if (ui->grab_ms > 0u && (ui->grab_ms += dt_ms) > MOVE_GRAB_MS) ui->grab_ms = 0u;
  if (ui->bump_ms > 0u && (ui->bump_ms += dt_ms) > MOVE_BUMP_MS) ui->bump_ms = 0u;
  if (ui->shake_ms > 0u && (ui->shake_ms += dt_ms) > MOVE_SHAKE_MS) ui->shake_ms = 0u;
  if (ui->nudge_ms > 0u && (ui->nudge_ms += dt_ms) > MOVE_NUDGE_MS) ui->nudge_ms = 0u;
  if (ui->ex_anim_ms > 0u) {
    ui->ex_anim_ms = (dt_ms >= ui->ex_anim_ms) ? 0u : (ui->ex_anim_ms - dt_ms);
  }
  turn_tick(&ui->copy_icon, dt_ms);
  turn_tick(&ui->turn_parts, dt_ms);
  turn_tick(&ui->turn_built, dt_ms);
  turn_tick(&ui->turn_others, dt_ms);
  for (uint32_t i = 0u; i < DP_PROOF_MAX_VERSIONS; i++) turn_tick(&ui->turn_other_parts[i], dt_ms);
  if (ui->lang_glide_ms > 0u && (ui->pane != DP_CATALOG_VIEW_INSPECT ||
      (ui->lang_glide_ms += dt_ms) > DP_TOK_MS_PROGRESS_STAGGER + DP_TOK_MS_PROGRESS_GLIDE)) {
    ui->lang_glide_ms = 0u;
  }
  if (ui->mk_others_dir == 1) {
    ui->mk_others_ms += dt_ms;
    if (ui->mk_others_ms >= MK_OTHERS_SETTLE_MS) {
      ui->mk_others_dir = 0;
      ui->mk_others_ms = 0u;
      ui->ins_reveal_scroll = -1;
    }
  } else if (ui->mk_others_dir == -1) {
    ui->mk_others_ms += dt_ms;
    if (ui->mk_others_ms >= MK_OTHERS_CLOSE_MS) {
      ui->mk_others_dir = 0;
      ui->mk_others_ms = 0u;
    }
    ui->ins_reveal_scroll = -1;
  }
  if (ui->np_ms > 0u && (ui->np_ms += dt_ms) > MOVE_PLATE_MS) ui->np_ms = 0u;
  if (ui->lift_ms > 0u && (ui->lift_ms += dt_ms) - 1u >= MOVE_LIFT_MS) {
    ui->lift_ms = 0u;
    ui->lift_old = -1;
  }
  if (ui->glow_ms < MOVE_GLOW_WAIT_MS + MOVE_GLOW_MS) ui->glow_ms += dt_ms;
  if (ui->glow_old >= 0 && (ui->glow_old_ms += dt_ms) >= MOVE_GLOW_MS) ui->glow_old = -1;

  catalog_layout lay;
  compute_layout(ui, cat, &lay);

  if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
    if (ui->ins_reveal_scroll >= 0 && ui->mk_others_dir == 1 && cat &&
        ui->selected >= 0 && (uint32_t)ui->selected < cat->count) {
      ins_layout Lrev;
      ins_compute(ui, &cat->games[ui->selected], &lay, &Lrev);
      int want_s = ui->ins_reveal_scroll < Lrev.max_scroll ? ui->ins_reveal_scroll : Lrev.max_scroll;
      if (want_s > ui->ins_scroll) {
        ui->ins_scroll = want_s;
        ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
      }
    }
    int moving_scroll = dp_ui_smooth_scroll_step(&ui->ins_scroll_vis, (double)ui->ins_scroll, dt_ms,
                                                 ui->motion == DP_MOTION_CALM);
    if (moving_scroll) {
      if (ui->ins_scroll_thumb_ms < 250u) ui->ins_scroll_thumb_ms = 250u;
    } else if (ui->ins_scroll_thumb_ms > 0u) {
      ui->ins_scroll_thumb_ms = (dt_ms >= ui->ins_scroll_thumb_ms) ? 0u : (ui->ins_scroll_thumb_ms - dt_ms);
    }
  } else {
    ui->ins_scroll_thumb_ms = 0u;
    ui->ins_reveal_scroll = -1;
    if (ui->grid_mode) {
      int moving_grid = dp_ui_smooth_scroll_step(&ui->grid_scroll_vis, (double)ui->grid_scroll, dt_ms,
                                                 ui->motion == DP_MOTION_CALM);
      if (moving_grid) {
        if (ui->grid_scroll_thumb_ms < 250u) ui->grid_scroll_thumb_ms = 250u;
      } else if (ui->grid_scroll_thumb_ms > 0u) {
        ui->grid_scroll_thumb_ms = (dt_ms >= ui->grid_scroll_thumb_ms) ? 0u : (ui->grid_scroll_thumb_ms - dt_ms);
      }
    } else {
      ui->grid_scroll_thumb_ms = 0u;
    }
  }
  {
    int tx[2] = { lay.tab0_x, lay.tab1_x }, tw[2] = { lay.tab0_w, lay.tab1_w };
    int ty[2] = { lay.tab0_y, lay.tab1_y }, th[2] = { lay.tab0_h, lay.tab1_h };
    for (int t = 0; t < 2; t++) {
      turn_tick(&ui->tab_ink[t], dt_ms);
      int lit = ui->tab_idx == t || point_in_box(ui->hover_x, ui->hover_y, tx[t], ty[t], tw[t], th[t]);
      turn_aim(&ui->tab_ink[t], lit, DP_TOK_MS_TAB_COLOUR, ease_css, 0);
    }
    int sx[2] = { lay.btn_l_x, lay.btn_r_x }, sw[2] = { lay.btn_l_w, lay.btn_r_w };
    int sy[2] = { lay.btn_l_y, lay.btn_r_y }, sh[2] = { lay.btn_l_h, lay.btn_r_h };
    for (int k = 0; k < 2; k++) {
      if (ui->shoulder_ms[k] > 0u && (ui->shoulder_ms[k] += dt_ms) - 1u >= DP_TOK_MS_SHOULDER_HELD) ui->shoulder_ms[k] = 0u;
      turn_tick(&ui->shoulder[k], dt_ms);
      int down = ui->shoulder_ms[k] > 0u ||
                 (ui->mouse_down && point_in_box(ui->hover_x, ui->hover_y, sx[k], sy[k], sw[k], sh[k]));
      turn_aim(&ui->shoulder[k], down, DP_TOK_MS_SHOULDER_PRESS, ease_css, 0);
    }
  }
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  int vpos = 0;
  if (at_sys) {
    vpos = (ui->sys_sel >= 0 && ui->sys_sel < sys_count) ? ui->sys_sel : 0;
  } else {
    (void)count_visible_games(ui, cat, ui->selected, &vpos);
    if (vpos < 0) vpos = 0;
  }

  /* another card chosen in the same row: the cursor takes hold of it, its light fades in and the last one's out;
     another row, or the first look, starts with everything at rest but the light */
  int row = (at_sys ? 1 : 0) | (ui->tab_idx << 1) | (ui->search_active ? 4 : 0) | (ui->in_system_view ? 8 : 0);
  if (ui->move_key != vpos + 1 || ui->move_row != row + 1) {
    int first = (ui->move_key == 0);
    int same_row = (ui->move_row == row + 1);
    if (same_row && !first) {
      /* the card left dims from wherever it was and the chosen one brightens from wherever it was */
      int was = ui->move_key - 1;
      int left = lift_level(ui, was, was);
      int now = lift_level(ui, vpos, was);
      ui->lift_from[0] = now;
      ui->lift_from[1] = left;
      ui->lift_old = was;
      ui->lift_ms = 1u;
    } else {
      ui->lift_ms = 0u;
      ui->lift_old = -1;
    }
    if (same_row) {
      ui->glow_old_from = glow_level(ui);
      ui->glow_old = ui->glow_old_from > 0 ? ui->move_key - 1 : -1;
      ui->glow_old_ms = 0u;
      if (ui->motion != DP_MOTION_CALM) ui->grab_ms = 1u;
    } else {
      ui->glow_old = -1;
    }
    ui->glow_ms = first ? MOVE_GLOW_WAIT_MS + MOVE_GLOW_MS : 0u;
    ui->move_key = vpos + 1;
    ui->move_row = row + 1;
  }

  /* another row altogether, a system entered or left or the tab turned: the one that was showing leaves first */
  if (ui->swap_phase == 1) {
    ui->swap_ms += dt_ms;
    if (ui->swap_ms >= MOVE_SWAP_OUT_MS) {
      ui->swap_phase = 2;
      ui->swap_ms -= MOVE_SWAP_OUT_MS;
    }
  } else if (ui->swap_phase == 2) {
    ui->swap_ms += dt_ms;
    if (ui->swap_ms >= MOVE_SWAP_IN_MS) ui->swap_phase = 0;
  }
  int level = (at_sys ? 1 : 0) | (ui->tab_idx << 1);
  if (ui->swap_level != level + 1) {
    int was_tab = (ui->swap_level > 0) ? ((ui->swap_level - 1) >> 1) : ui->tab_idx;
    /* Do not trigger the 620 ms Systems<->Games swap animation when typing/deleting search characters */
    int search_narrow = (ui->search_active || ui->swap_was_search) && ui->tab_idx == was_tab;
    if (ui->swap_level != 0 && !search_narrow && ui->motion != DP_MOTION_CALM && ui->pane == DP_CATALOG_VIEW_ROW) {
      ui->row_old = ui->row_now;
      ui->swap_dir = ui->tab_idx != was_tab ? (ui->tab_idx > was_tab ? 1 : -1) : (at_sys ? -1 : 1);
      ui->swap_phase = 1;
      ui->swap_ms = 0u;
    } else {
      ui->swap_phase = 0;
    }
    ui->swap_level = level + 1;
  }
  ui->swap_was_search = ui->search_active;
  if (ui->motion == DP_MOTION_CALM) ui->swap_phase = 0;

  /* Back and the system's name come and go as the new row arrives, not as the old one leaves: they fade in or out,
     from where they are, while Settings and About glide over for Back (showInside()); with Calm motion and on the
     first frame, at once */
  {
    int real = (ui->pane == DP_CATALOG_VIEW_ROW && lay.show_back) ? 1 : 0;
    int want = (ui->pane == DP_CATALOG_VIEW_ROW && ui->swap_phase == 1 && ui->inside_aim >= 0) ? ui->inside_aim : real;
    if (real) {
      snprintf(ui->inside_cid, sizeof ui->inside_cid, "%s", ui->filter_console);
      const char *plat = NULL;
      for (size_t gi = 0u; cat && gi < cat->count && !plat; gi++) {
        if (ci_eq_s(cat->games[gi].console_id, ui->filter_console)) plat = cat->games[gi].platform;
      }
      snprintf(ui->inside_name, sizeof ui->inside_name, "%s", canonical_console_name(ui->filter_console, plat));
      ui->inside_back_w = lay.btn_back_w;
    }
    if (ui->inside_ms > 0u && (ui->inside_ms += dt_ms) - 1u >= DP_TOK_MS_CORNER_GLIDE) ui->inside_ms = 0u;
    if (ui->pane != DP_CATALOG_VIEW_ROW) {
      /* behind a game's page the row stands as it was, and what changes there shows at once */
      ui->inside_ms = 0u;
    } else if (ui->inside_aim < 0 || ui->motion == DP_MOTION_CALM) {
      ui->inside_aim = want;
      ui->inside_ms = 0u;
    } else if (want != ui->inside_aim) {
      double gap = (double)(ui->inside_back_w + 10);
      ui->inside_from = (float)inside_strength(ui);
      ui->inside_dx_from = (float)(inside_shift(ui) + (want ? -gap : gap));
      ui->inside_aim = want;
      ui->inside_ms = 1u;
    }
  }

  if (ui->drag_active && ui->drag_moved) {
    row_state_take(ui, &ui->row_now);
    ui->cam_last = ui->cam_x;
    ui->cam_from = ui->cam_to = ui->cam_x;
    return;
  }

  /* the row glides to the chosen card in 420 ms (or 160..260 ms on drag snap-back) on the site's curve,
     from wherever it is; a place set from outside, as entering a system sets it, is where it rests */
  float target = (float)vpos * (float)lay.card_step;
  uint32_t dur = ui->cam_dur ? ui->cam_dur : MOVE_ROW_MS;
  if (ui->cam_x != ui->cam_last) {
    ui->cam_from = ui->cam_to = ui->cam_x;
    ui->cam_dur = MOVE_ROW_MS;
    ui->cam_ms = MOVE_ROW_MS;
    dur = MOVE_ROW_MS;
  }
  if (ui->motion == DP_MOTION_CALM) {
    ui->cam_x = ui->cam_from = ui->cam_to = target;
    ui->cam_dur = MOVE_ROW_MS;
  } else {
    if (target != ui->cam_to) {
      ui->cam_from = ui->cam_x;
      ui->cam_to = target;
      ui->cam_dur = MOVE_ROW_MS;
      dur = MOVE_ROW_MS;
      ui->cam_ms = 0u;
    }
    if (ui->cam_ms < dur) ui->cam_ms += dt_ms;
    if (ui->cam_ms >= dur) {
      ui->cam_x = ui->cam_to;
      ui->cam_dur = MOVE_ROW_MS;
    } else {
      ui->cam_x = ui->cam_from + (ui->cam_to - ui->cam_from) * (float)ease_glide((double)ui->cam_ms / (double)dur);
    }
  }
  ui->cam_last = ui->cam_x;
  row_state_take(ui, &ui->row_now);
}

void dp_catalog_ui_set_note(dp_catalog_ui *ui, const char *note, int is_error) {
  if (!ui) return;
  snprintf(ui->note, sizeof ui->note, "%s", note ? note : "");
  ui->note_is_error = is_error ? 1 : 0;
  ui->note_ms = (note && note[0]) ? (is_error ? 8000u : 3200u) : 0u;
}

int dp_catalog_ui_wants_text_input(const dp_catalog_ui *ui) {
  return (ui && ui->search_active && !ui->search_in_results &&
          ui->pane == DP_CATALOG_VIEW_ROW && !ui->quit_confirm_open) ? 1 : 0;
}

static void catalog_handle_text_internal(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const char *text_utf8,
  int backspace,
  int from_osk
) {
  if (!dp_catalog_ui_wants_text_input(ui)) return;
  if (backspace) {
    size_t len = strlen(ui->search_query);
    if (len > 0u) {
      size_t n = len - 1u;
      while (n > 0u && ((unsigned char)ui->search_query[n] & 0xC0u) == 0x80u) n--;
      ui->search_query[n] = '\0';
    }
  }
  if (text_utf8 && text_utf8[0]) {
    size_t len = strlen(ui->search_query);
    const size_t cap = sizeof ui->search_query;
    const unsigned char *p = (const unsigned char *)text_utf8;
    while (*p && len + 1u < cap) {
      unsigned char c0 = p[0];
      if (c0 < 0x80u) {
        if (c0 == '/' && len == 0u) { p++; continue; }
        if (c0 >= 32u && c0 <= 126u) ui->search_query[len++] = (char)c0;
        p++;
      } else if ((c0 & 0xE0u) == 0xC0u) {
        if (c0 >= 0xC2u && (p[1] & 0xC0u) == 0x80u) {
          if (len + 2u < cap) {
            ui->search_query[len++] = (char)p[0];
            ui->search_query[len++] = (char)p[1];
          }
          p += 2;
        } else {
          p++;
        }
      } else if ((c0 & 0xF0u) == 0xE0u) {
        if ((p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u &&
            !(c0 == 0xE0u && p[1] < 0xA0u) && !(c0 == 0xEDu && p[1] >= 0xA0u)) {
          if (len + 3u < cap) {
            ui->search_query[len++] = (char)p[0];
            ui->search_query[len++] = (char)p[1];
            ui->search_query[len++] = (char)p[2];
          }
          p += 3;
        } else {
          p++;
        }
      } else if ((c0 & 0xF8u) == 0xF0u) {
        if (c0 <= 0xF4u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u &&
            !(c0 == 0xF0u && p[1] < 0x90u) && !(c0 == 0xF4u && p[1] >= 0x90u)) {
          if (len + 4u < cap) {
            ui->search_query[len++] = (char)p[0];
            ui->search_query[len++] = (char)p[1];
            ui->search_query[len++] = (char)p[2];
            ui->search_query[len++] = (char)p[3];
          }
          p += 4;
        } else {
          p++;
        }
      } else {
        p++;
      }
    }
    ui->search_query[len] = '\0';
  }
  if (from_osk) {
    if (text_utf8 && text_utf8[0]) ui->osk_had_input = 1;
    if (!ui->search_query[0]) ui->osk_had_input = 0;
  } else {
    ui->osk_had_input = 0;
  }
  ui->grid_scroll = 0;
  ui->grid_scroll_vis = 0.0;
  clamp_state(ui, cat);
}

void dp_catalog_ui_handle_text(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const char *text_utf8,
  int backspace
) {
  catalog_handle_text_internal(ui, cat, text_utf8, backspace, 0);
}

/* Draws the nameplate's lines with ellipsis computed against final resting `max_tw`. */
static void draw_nameplate_lines(
  uint32_t *dst,
  int dw,
  int dh,
  int tx,
  int ty,
  int max_tw,
  int l1_lines,
  int has_key,
  const char *l1,
  const char *l2,
  const char *l3,
  uint32_t np_ink,
  uint32_t np_dim,
  uint32_t np_blue
) {
  if (l1[0]) {
    uint32_t c1 = has_key ? np_ink : np_dim;
    if (l1_lines >= 2 && max_tw > 0) {
      int st[INS_MAX_LINES], ln[INS_MAX_LINES];
      int n = ins_wrap(DP_FONT_14, l1, (double)max_tw, st, ln);
      if (n >= 2) {
        ins_draw_n(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_14, NP_NAME_LINE), DP_FONT_14, c1, l1 + st[0], ln[0]);
        ty += NP_NAME_LINE;
        dp_font_draw_clipped(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_14, NP_NAME_LINE), max_tw,
                             DP_FONT_14, c1, l1 + st[1]);
        ty += NP_NAME_LINE + 1;
      } else {
        dp_font_draw_clipped(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_14, NP_NAME_LINE), max_tw,
                             DP_FONT_14, c1, l1);
        ty += NP_NAME_LINE + 1;
      }
    } else {
      dp_font_draw_clipped(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_14, NP_NAME_LINE), max_tw,
                           DP_FONT_14, c1, l1);
      ty += NP_NAME_LINE + 1;
    }
  }
  if (l2[0]) {
    dp_font_draw_clipped(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_11_5, NP_DETAIL_LINE), max_tw,
                         DP_FONT_11_5, np_dim, l2);
    ty += NP_DETAIL_LINE + 1;
  }
  if (l3[0]) {
    dp_font_draw_clipped(dst, dw, dh, tx, ty + dp_font_line_top(DP_FONT_11_5, NP_DETAIL_LINE), max_tw,
                         DP_FONT_11_5, np_blue, l3);
  }
}

typedef struct quit_card_box {
  int cx, cy, cw, ch;
  int head_h;
  int b0_x, b0_y, b0_w, b0_h;
  int b1_x, b1_y, b1_w, b1_h;
} quit_card_box;

static void compute_quit_card(int W, int H, quit_card_box *q) {
  int pad = (W <= 420) ? DP_TOK_SHEET_PAD_NARROW_X : DP_TOK_SHEET_PAD_X;
  int cw = W - 40;
  if (cw > 380) cw = 380;
  if (cw < 240) cw = W - 16;
  if (cw < 160) cw = W;
  int head_h = (H <= 500) ? DP_TOK_SHEET_HEAD_COMPACT_H : DP_TOK_SHEET_HEAD_H;
  int btn_h = DP_TOK_BTN_H;
  int ch = head_h + pad + btn_h + DP_TOK_ITEM_GAP + btn_h + pad;
  if (ch > H - 16) ch = H - 16;
  q->cw = cw;
  q->ch = ch;
  q->head_h = head_h;
  q->cx = (W - cw) / 2;
  q->cy = (H - ch) / 2;
  int bx = q->cx + pad;
  int bw = cw - pad * 2;
  int by = q->cy + head_h + pad;
  q->b0_x = bx; q->b0_y = by; q->b0_w = bw; q->b0_h = btn_h;
  q->b1_x = bx; q->b1_y = by + btn_h + DP_TOK_ITEM_GAP; q->b1_w = bw; q->b1_h = btn_h;
}

static void render_quit_confirm(const dp_catalog_ui *ui, const dp_theme_palette *pal, uint32_t *fb, int W, int H) {
  if (!ui || !ui->quit_confirm_open || !fb || !pal) return;
  dp_ui_blend_rect(fb, W, H, 0, 0, W, H, DP_TOK_RGBA8888(5, 10, 36, 140));
  quit_card_box q;
  compute_quit_card(W, H, &q);
  dp_ui_draw_notched_box(fb, W, H, q.cx, q.cy, q.cw, q.ch, pal->paper, pal->line, DP_TOK_FRAME_PX);
  const char *title = "Exit Dreamports?";
  int tw = dp_font_measure(DP_FONT_16, title);
  dp_font_draw(fb, W, H, q.cx + (q.cw - tw) / 2,
               q.cy + dp_font_line_top(DP_FONT_16, q.head_h - 2), DP_FONT_16, pal->ink, title);
  dp_ui_fill_rect(fb, W, H, q.cx, q.cy + q.head_h - 2, q.cw, 2, pal->line);

  /* Keep browsing [default] */
  int hov0 = point_in_box(ui->hover_x, ui->hover_y, q.b0_x, q.b0_y, q.b0_w, q.b0_h);
  int dy0 = (hov0 && ui->mouse_down) ? 2 : 0;
  uint32_t bg0 = hov0 ? pal->act : pal->sky;
  uint32_t fg0 = hov0 ? pal->on_act : DP_TOK_ON_SKY;
  dp_ui_draw_notched_box(fb, W, H, q.b0_x, q.b0_y + dy0, q.b0_w, q.b0_h, bg0, bg0, DP_TOK_FRAME_PX);
  const char *l0 = "Keep browsing";
  int w0 = dp_font_measure(DP_FONT_15, l0);
  dp_font_draw(fb, W, H, q.b0_x + (q.b0_w - w0) / 2,
               q.b0_y + dy0 + dp_font_line_top(DP_FONT_15, q.b0_h), DP_FONT_15, fg0, l0);
  if (ui->keyed && ui->quit_confirm_focus == 0) {
    dp_ui_draw_outline(fb, W, H, q.b0_x, q.b0_y + dy0, q.b0_w, q.b0_h,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
  }

  /* Exit */
  int hov1 = point_in_box(ui->hover_x, ui->hover_y, q.b1_x, q.b1_y, q.b1_w, q.b1_h);
  int dy1 = (hov1 && ui->mouse_down) ? 2 : 0;
  dp_ui_draw_notched_box(fb, W, H, q.b1_x, q.b1_y + dy1, q.b1_w, q.b1_h,
                         hov1 ? pal->hover : pal->paper, hov1 ? pal->blue : pal->sky, DP_TOK_FRAME_PX);
  const char *l1 = "Exit";
  int w1 = dp_font_measure(DP_FONT_15, l1);
  dp_font_draw(fb, W, H, q.b1_x + (q.b1_w - w1) / 2,
               q.b1_y + dy1 + dp_font_line_top(DP_FONT_15, q.b1_h), DP_FONT_15, pal->ink, l1);
  if (ui->keyed && ui->quit_confirm_focus == 1) {
    dp_ui_draw_outline(fb, W, H, q.b1_x, q.b1_y + dy1, q.b1_w, q.b1_h,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->blue);
  }
}

/* Back on a game's page */
static void render_page_back(const dp_catalog_ui *ui, const catalog_layout *lay, const dp_theme_palette *pal, uint32_t *fb) {
  if (lay->w > DP_TOK_BP_PHONE_W && lay->h <= 500) {
    /* a phone held sideways keeps Back at the foot of a rail of its own */
    catalog_layout rail = *lay;
    rail.corner_y = lay->h - 10 - lay->corner_h;
    render_corners(ui, &rail, pal, fb);
  } else {
    render_corners(ui, lay, pal, fb);
  }
}

/* Subtle pal->page gradient scrims behind the top and bottom bars so tabs and corners stay sharp over the label wall. */
static void draw_bar_scrims(uint32_t *fb, int W, int H, int top_h, int bot_h, uint32_t page_col, int level) {
  if (!fb || W <= 0 || H <= 0 || level <= 0) return;
  uint32_t p_r = page_col & 0xFFu;
  uint32_t p_g = (page_col >> 8) & 0xFFu;
  uint32_t p_b = (page_col >> 16) & 0xFFu;

  int t_solid = top_h - 6;
  int t_fade = 16;
  int t_end = t_solid + t_fade;
  if (t_end > H) t_end = H;
  for (int y = 0; y < t_end; y++) {
    int a = (y < t_solid) ? ((212 * level) >> 8)
                          : ((212 * level * (t_end - y)) / (256 * t_fade));
    if (a <= 0) continue;
    if (a > 255) a = 255;
    if (dp_canvas_rect(fb, W, H, 0, y, W, 1, rgba_with_alpha(page_col, (uint8_t)a))) continue;
    uint32_t ua = (uint32_t)a;
    uint32_t inv = 255u - ua;
    uint32_t pr = p_r * ua, pg = p_g * ua, pb = p_b * ua;
    uint32_t *row = fb + (size_t)y * (size_t)W;
    for (int x = 0; x < W; x++) {
      uint32_t bg = row[x];
      uint32_t r = (pr + (bg & 0xFFu) * inv) / 255u;
      uint32_t g = (pg + ((bg >> 8) & 0xFFu) * inv) / 255u;
      uint32_t b = (pb + ((bg >> 16) & 0xFFu) * inv) / 255u;
      row[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
  }

  int b_solid = bot_h - 6;
  int b_fade = 16;
  int b_start = H - b_solid - b_fade;
  if (b_start < t_end) b_start = t_end;
  int b_full = H - b_solid;
  for (int y = b_start; y < H; y++) {
    int a = (y >= b_full) ? ((196 * level) >> 8)
                          : ((196 * level * (y - b_start + 1)) / (256 * b_fade));
    if (a <= 0) continue;
    if (a > 255) a = 255;
    if (dp_canvas_rect(fb, W, H, 0, y, W, 1, rgba_with_alpha(page_col, (uint8_t)a))) continue;
    uint32_t ua = (uint32_t)a;
    uint32_t inv = 255u - ua;
    uint32_t pr = p_r * ua, pg = p_g * ua, pb = p_b * ua;
    uint32_t *row = fb + (size_t)y * (size_t)W;
    for (int x = 0; x < W; x++) {
      uint32_t bg = row[x];
      uint32_t r = (pr + (bg & 0xFFu) * inv) / 255u;
      uint32_t g = (pg + ((bg >> 8) & 0xFFu) * inv) / 255u;
      uint32_t b = (pb + ((bg >> 16) & 0xFFu) * inv) / 255u;
      row[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
  }
}

/* The whole screen as `ui` has it, into `fb`: the menu, or a game's page with the parts asked for. `hide_game` is
   a game whose card and light are left out of the row, as its picture is on its way to or from its page. */
static void render_scene(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t *fb, int W, int H, int parts, int hide_game) {
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  dp_theme_palette tinted = *dp_theme_palette_for(ui->theme_mode);
  dp_mark_tint_palette(&tinted, ui->logo_colour, ui->theme_mode);
  const dp_theme_palette *pal = &tinted;
  int ins_open = (ui->pane == DP_CATALOG_VIEW_INSPECT);

  if (ui->managed_allocs && !ui->labels_bg) {
    ui->labels_bg = dp_labels_bg_create();
  }
  int labels_level = 0;
  if (ui->managed_allocs) {
    if (ui->labels_hidden) {
      labels_level = 0;
    } else if (ui->page_phase == 1) {
      double lf = ui->ins_labels_from > 0.0 ? ui->ins_labels_from : 1.0;
      uint32_t lms = ui->page_ms;
      if (ui->motion == DP_MOTION_CALM && PAGE_CALM_IN_MS > 0u) {
        lms = (uint32_t)(((uint64_t)ui->page_ms * (uint64_t)DP_TOK_MS_LABELS_OUT) / (uint64_t)PAGE_CALM_IN_MS);
      }
      labels_level = (int)(lf * dp_ui_labels_open_level(lms) * 256.0 + 0.5);
    } else if (ins_open) {
      labels_level = 0;
    } else if (ui->labels_back_on) {
      labels_level = (int)(dp_ui_labels_close_level(ui->labels_back_ms, ui->labels_back_motion, ui->labels_back_from) * 256.0 + 0.5);
    } else {
      labels_level = 256;
    }
    dp_labels_bg_draw_level(ui->labels_bg, fb, W, H, lay.card_w, lay.row_y, pal, ui->theme_mode,
                            ui->motion, ui->anim_ms, labels_level, &ui->bg_cache);
    if (!ins_open && labels_level > 0) {
      draw_bar_scrims(fb, W, H, lay.top_h, lay.bot_h, pal->page, labels_level);
    }
  } else {
    dp_ui_draw_page_bg(fb, W, H, pal, ui->theme_mode, NULL);
  }

  /* a game's page keeps the top bar only when it is wide, and without its tabs; a phone's has none */
  int ins_wide = (lay.w > DP_TOK_BP_PHONE_W && lay.h > 500);
  if (!ins_open) ui->show_w = ui->show_h = 0;
  int search_matches = (!ins_open && ui->search_active && ui->search_query[0])
    ? count_visible_games(ui, cat, -1, NULL) : -1;
  if (!ins_open || ins_wide) render_topbar(ui, &lay, pal, fb, search_matches);
  if (!ins_open && lay.shelf_show) render_shelf_strip(ui, &lay, pal, fb);

  /* while the old row leaves, it and what stands with it, its nameplate and its system's name, are still the old
     ones: the new row's arrive with it (swapRow()'s build) */
  const catalog_layout lay_now = lay;
  dp_catalog_row_state row_real;
  int row_opacity = 255, row_dx = 0;
  int row_is_old = (!ins_open && ui->swap_phase == 1);
  if (!ins_open) swap_place(ui, W, &row_opacity, &row_dx);
  if (row_is_old) {
    row_state_take(ui, &row_real);
    row_state_put(ui, &ui->row_old);
    compute_layout(ui, cat, &lay);
  }

  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);
  const int *vis = vl.data;
  int dim_cursor = (ui->search_active && !ui->search_in_results) || ui->shelf_focused;
  int row_pos = -1, row_total = 0;
  int grid_now = is_grid_active(ui, at_sys) && vis_count > 0;

  if (ui->pane == DP_CATALOG_VIEW_INSPECT && vis_count > 0) {
    render_inspect_view(ui, cat, &lay, pal, fb, parts, NULL, 1.0);
  } else if (at_sys) {
    row_pos = (ui->sys_sel >= 0 && ui->sys_sel < sys_count) ? ui->sys_sel : 0;
    row_total = sys_count;
    if (ui->motion == DP_MOTION_CALM && !(ui->drag_active && ui->drag_moved)) {
      ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
    }
    for (int pass = 0; pass < 2; pass++) {
      for (int si = 0; si < sys_count; si++) {
        int is_foc = (si == ui->sys_sel);
        if ((pass == 0 && is_foc) || (pass == 1 && !is_foc)) continue;
        slot_box box;
        slot_place(&lay, si, ui->cam_x, &box);
        box.x += bump_shift(ui, &lay) + row_dx;
        if (box.x + box.w < -32 || box.x > W + 32) continue;
        int lift = lift_level(ui, si, ui->sys_sel);
        int card_hov = !ui->drag_moved && !ui->quit_confirm_open &&
                       point_in_box(ui->hover_x, ui->hover_y, box.x, box.y, box.w, box.h);
        if (!is_foc && card_hov && lift < 205) lift = 205;
        int op = (is_foc ? lift : edge_opacity(box.x + box.w / 2, W, lift)) * row_opacity / 255;
        if (op <= 0) continue;
        int press_dy = (is_foc && card_hov && ui->mouse_down) ? 2 : 0;
        slot_box draw_box = box;
        draw_box.y += press_dy;
        draw_system_tile(fb, &lay, pal, &systems[si], &draw_box, card_hov, op);
        if (is_foc) {
          ui->card_rect_x = box.x;
          ui->card_rect_y = box.y;
          ui->card_rect_w = box.w;
          ui->card_rect_h = box.h;
          draw_corner_cursor(fb, W, H, &lay, pal, ui->motion, ui->anim_ms, ui->grab_ms, dim_cursor);
        }
      }
    }
  } else if (vis_count == 0) {
    int cx = lay.center_x + shake_shift(ui, &lay);
    int cy = lay.row_y - lay.rise - lay.card_h / 2;
    dp_ui_blend_rect(fb, W, H, cx, cy, lay.card_w, lay.card_h, pal->hollow);
    dp_ui_draw_dashed_rect(fb, W, H, cx, cy, lay.card_w, lay.card_h, 2, 6, pal->line);
    /* the place is hollow, and the label under it says why (emptyPlace); with no game at all it says so itself */
    if (ui->async_loading && (!cat || cat->count == 0u)) {
      char lmsg[64];
      if (ui->async_loaded_count > 0) {
        snprintf(lmsg, sizeof lmsg, "Loading Dreamports (%d)...", ui->async_loaded_count);
      } else {
        snprintf(lmsg, sizeof lmsg, "Loading Dreamports...");
      }
      int mtw = dp_font_measure(DP_FONT_MD, lmsg);
      dp_font_draw(fb, W, H, cx + (lay.card_w - mtw) / 2,
                   cy + (lay.card_h - dp_font_line_height(DP_FONT_MD)) / 2,
                   DP_FONT_MD, pal->dim, lmsg);
    } else if (!cat || cat->count == 0u) {
      const char *msg = "No Dreamports yet";
      int mtw = dp_font_measure(DP_FONT_MD, msg);
      dp_font_draw(fb, W, H, cx + (lay.card_w - mtw) / 2,
                   cy + (lay.card_h - dp_font_line_height(DP_FONT_MD)) / 2,
                   DP_FONT_MD, pal->dim, msg);
    }
    ui->card_rect_x = cx;
    ui->card_rect_y = cy;
    ui->card_rect_w = lay.card_w;
    ui->card_rect_h = lay.card_h;
  } else if (grid_now) {
    int vpos = find_visible_pos(vis, vis_count, ui->selected);
    row_pos = vpos;
    row_total = vis_count;
    render_grid_view(ui, cat, &lay, pal, fb, vis, vis_count, vpos, dim_cursor);
  } else {
    int vpos = find_visible_pos(vis, vis_count, ui->selected);
    row_pos = vpos;
    row_total = vis_count;
    if (ui->motion == DP_MOTION_CALM && !(ui->drag_active && ui->drag_moved)) {
      ui->cam_x = (float)vpos * (float)lay.card_step;
    }

    if (!ui->search_query[0] && (ui->tab_idx != 0 || ui->shelf == DP_CATALOG_SHELF_SYSTEMS)) {
      const char *hdr_cid = ui->filter_console[0] ? ui->filter_console
        : (sys_count > 0 ? systems[0].id : cat->games[vis[vpos]].console_id);
      const char *hdr_name = canonical_console_name(hdr_cid, cat->games[vis[vpos]].platform);
      /* inside a system, its name fades in with Back */
      int head_op = (ui->filter_console[0] && sys_count >= 1) ? (int)(255.0 * inside_strength(ui) + 0.5) : 255;
      draw_row_head(fb, &lay, pal, hdr_cid, hdr_name, head_op);
    }

    for (int pass = 0; pass < 2; pass++) {
      for (int vi = 0; vi < vis_count; vi++) {
        int is_foc = (vi == vpos);
        if ((pass == 0 && is_foc) || (pass == 1 && !is_foc)) continue;
        const dp_catalog_game *g = &cat->games[vis[vi]];
        slot_box box;
        slot_place(&lay, vi, ui->cam_x, &box);
        box.x += bump_shift(ui, &lay) + row_dx + (is_foc ? shake_shift(ui, &lay) : 0);
        if (box.x + box.w < -32 || box.x > W + 32) continue;
        int lift = lift_level(ui, vi, vpos);
        int card_hov = !ui->drag_moved && !ui->quit_confirm_open &&
                       point_in_box(ui->hover_x, ui->hover_y, box.x, box.y, box.w, box.h);
        if (!is_foc && card_hov && lift < 205) lift = 205;
        int op = (is_foc ? lift : edge_opacity(box.x + box.w / 2, W, lift)) * row_opacity / 255;
        if (op <= 0) continue;
        int light = (is_foc ? glow_level(ui) : (vi == ui->glow_old ? glow_old_level(ui) : 0)) * row_opacity / 255;
        int press_dy = (is_foc && card_hov && ui->mouse_down) ? 2 : 0;
        slot_box draw_box = box;
        draw_box.y += press_dy;
        if (vis[vi] != hide_game) {
          draw_game_tile(ui, fb, &lay, pal, g, vis[vi], &draw_box, is_foc, card_hov, op, light);
        }
        if (is_foc) {
          ui->card_rect_x = box.x;
          ui->card_rect_y = box.y;
          ui->card_rect_w = box.w;
          ui->card_rect_h = box.h;
          if (vis[vi] != hide_game) {
            catalog_layout clay = lay;
            clay.center_x += shake_shift(ui, &lay);
            draw_corner_cursor(fb, W, H, &clay, pal, ui->motion, ui->anim_ms, ui->grab_ms, dim_cursor);
          }
        }
      }
    }
  }

  /* Auto-width Nameplate under stage row (hidden in Grid View where each card has its own caption footer) */
  if (ui->pane == DP_CATALOG_VIEW_ROW && !grid_now) {
    char l1[160], l2[160], l3[160];
    format_nameplate_text(ui, cat, systems, sys_count, at_sys, vis, vis_count,
                          l1, sizeof l1, l2, sizeof l2, l3, sizeof l3);
    int hov = !ui->quit_confirm_open &&
              point_in_box(ui->hover_x, ui->hover_y, lay.np_x, lay.np_y, lay.np_w, lay.np_h);
    int np_dy = (hov && ui->mouse_down) ? 2 : 0;
    /* new words: the box glides from the size it had to the new one in 300 ms, and the words fade in
       over 240, rising 6 (updatePlate()) */
    uint32_t key = 2166136261u;
    for (const char *s = l1; *s; s++) key = (key ^ (uint8_t)*s) * 16777619u;
    key = (key ^ 0x1fu) * 16777619u;
    for (const char *s = l2; *s; s++) key = (key ^ (uint8_t)*s) * 16777619u;
    key = (key ^ 0x1fu) * 16777619u;
    for (const char *s = l3; *s; s++) key = (key ^ (uint8_t)*s) * 16777619u;
    key = (key ^ 0x1fu) * 16777619u;
    key = (key ^ (uint32_t)lay.np_key_w) * 16777619u;
    if (key == 0u) key = 1u;
    if (key != ui->np_key) {
      if (ui->np_key != 0u && ui->motion != DP_MOTION_CALM) {
        ui->np_from_w = ui->np_shown_w;
        ui->np_from_h = ui->np_shown_h;
        ui->np_ms = 1u;
      } else {
        ui->np_ms = 0u;
      }
      ui->np_key = key;
    }
    int pw = lay.np_w, ph = lay.np_h, rise = 0, ta = 255;
    if (ui->np_ms > 0u && ui->motion != DP_MOTION_CALM) {
      double g = ease_glide((double)(ui->np_ms - 1u) / (double)MOVE_PLATE_MS);
      double t = ease_out((double)(ui->np_ms - 1u) / (double)MOVE_PLATE_TEXT_MS);
      pw = ui->np_from_w + js_round((double)(lay.np_w - ui->np_from_w) * g);
      ph = ui->np_from_h + js_round((double)(lay.np_h - ui->np_from_h) * g);
      rise = js_round(6.0 * (1.0 - t));
      ta = (int)(255.0 * t + 0.5);
    }
    ui->np_shown_w = pw;
    ui->np_shown_h = ph;
    int px = lay.np_x + (lay.np_w - pw) / 2;
    int py_box = lay.np_y + np_dy;
    dp_ui_draw_notched_box(fb, W, H, px + 2, py_box + 2, pw - 4, ph - 4,
                           hov ? pal->hover : pal->paper, pal->line, 2);
    if (lay.np_key_w > 0 && pw >= lay.np_key_w + 24) {
      dp_ui_draw_hint(fb, W, H, px + 2 + 8, py_box, ph, DP_HINT_ACTIVATE, ui->input_mode, pal, 0);
    }
    /* each line's letters stand in the middle of its line's height */
    int tx = lay.np_text_x - lay.np_x + px;
    int ty = lay.np_text_y + np_dy + (ph - lay.np_h) / 2 + rise;
    uint32_t np_ink = rgba_with_alpha(pal->ink, (uint8_t)ta);
    uint32_t np_dim = rgba_with_alpha(pal->dim, (uint8_t)ta);
    uint32_t np_blue = rgba_with_alpha(pal->blue, (uint8_t)ta);
    if (ui->np_ms > 0u && ui->motion != DP_MOTION_CALM) {
      /* clip geometrically to [px + 4, px + pw - 4) using persistent ui->np_fade_buf (zero per-frame malloc/free) */
      int clip_x0 = px + 4; if (clip_x0 < 0) clip_x0 = 0;
      int clip_x1 = px + pw - 4; if (clip_x1 > W) clip_x1 = W;
      int clip_y0 = py_box + 2; if (clip_y0 < 0) clip_y0 = 0;
      int clip_y1 = py_box + ph - 2; if (clip_y1 > H) clip_y1 = H;
      if (clip_x1 > clip_x0 && clip_y1 > clip_y0 && dp_canvas_on(fb)) {
        dp_canvas_clip(fb, clip_x0, clip_y0, clip_x1 - clip_x0, clip_y1 - clip_y0);
        draw_nameplate_lines(fb, W, H, tx, ty, lay.np_text_w, lay.np_l1_lines,
                             lay.np_key_w > 0, l1, l2, l3, np_ink, np_dim, np_blue);
        dp_canvas_unclip(fb);
      } else if (clip_x1 > clip_x0 && clip_y1 > clip_y0) {
        int bx0 = tx < clip_x0 ? tx : clip_x0; if (bx0 < 0) bx0 = 0;
        int bx1 = tx + lay.np_text_w + 16; if (bx1 < clip_x1) bx1 = clip_x1; if (bx1 > W) bx1 = W;
        int by0 = ty - 4; if (by0 > clip_y0) by0 = clip_y0; if (by0 < 0) by0 = 0;
        int by1 = clip_y1 + 12; if (by1 > H) by1 = H;
        int bw = bx1 - bx0, bh = by1 - by0;
        int need = bw * bh;
        uint32_t *strip = NULL;
        if (bw > 0 && bh > 0) {
          if (ui->np_fade_buf.cap < need) {
            uint32_t *p = (uint32_t *)realloc(ui->np_fade_buf.pixels, (size_t)need * sizeof(uint32_t));
            if (p) {
              ui->np_fade_buf.pixels = p;
              ui->np_fade_buf.cap = need;
            }
          }
          if (ui->np_fade_buf.cap >= need) strip = ui->np_fade_buf.pixels;
        }
        if (strip) {
          for (int r = 0; r < bh; r++) {
            memcpy(strip + (size_t)r * (size_t)bw, fb + (size_t)(by0 + r) * (size_t)W + bx0, (size_t)bw * sizeof(uint32_t));
          }
          draw_nameplate_lines(strip, bw, bh, tx - bx0, ty - by0, lay.np_text_w, lay.np_l1_lines,
                               lay.np_key_w > 0, l1, l2, l3, np_ink, np_dim, np_blue);
          int cw = clip_x1 - clip_x0;
          for (int y = clip_y0; y < clip_y1; y++) {
            memcpy(fb + (size_t)y * (size_t)W + clip_x0,
                   strip + (size_t)(y - by0) * (size_t)bw + (clip_x0 - bx0), (size_t)cw * sizeof(uint32_t));
          }
        } else {
          draw_nameplate_lines(fb, W, H, tx, ty, lay.np_text_w, lay.np_l1_lines,
                               lay.np_key_w > 0, l1, l2, l3, np_ink, np_dim, np_blue);
        }
      }
    } else {
      draw_nameplate_lines(fb, W, H, tx, ty, lay.np_text_w, lay.np_l1_lines,
                           lay.np_key_w > 0, l1, l2, l3, np_ink, np_dim, np_blue);
    }
  }

  vis_list_free(&vl);

  /* a system left: its name fades out where it stood, as Back does */
  if (!ins_open && ui->inside_aim == 0 && ui->inside_cid[0]) {
    int head_op = (int)(255.0 * inside_strength(ui) + 0.5);
    if (head_op > 0) draw_row_head(fb, &lay, pal, ui->inside_cid, ui->inside_name, head_op);
  }

  if (row_is_old) {
    row_state_put(ui, &row_real);
    lay = lay_now;
  }

  /* Quiet centered status note pill; clear of draw_row_head and phone hero tiles on short windows (H <= 480) */
  const char *note_str = ui->note[0] ? ui->note : (cat && cat->warning_count > 0u ? cat->warnings[0] : "");
  int note_warn = (!ui->note[0] && cat && cat->warning_count > 0u);
  int phone_ins_err = (ins_open && lay.w <= DP_TOK_BP_PHONE_W && ui->note[0] && ui->note_is_error);
  int note_in_bot_bar = 0;
  if (note_str[0] && (!ins_open || phone_ins_err)) {
    int ntw = dp_font_measure(DP_FONT_SM, note_str);
    int wrap_err = (ui->note_is_error && ntw + 20 > W - 40);
    int lh = dp_font_line_height(DP_FONT_SM);
    int pw = wrap_err ? (W - 40) : (ntw + 20);
    if (pw > W - 40) pw = W - 40;
    int ph = wrap_err ? (lh * 2 + 16) : 24;
    int px = (W - pw) / 2;
    int py = ins_open ? 8 : (lay.top_h + 6);
    if (ins_open) {
      /* On short windows or phone inspect, keep the pill clear of the top hero tile by docking above the bottom bar */
      if (H <= 480 || lay.w <= DP_TOK_BP_PHONE_W) {
        py = H - lay.bot_h - ph - 8;
        if (py < 8) py = 8;
      }
    } else {
      int cur_top = lay.row_y - lay.rise - lay.card_h / 2 - lay.cg;
      int head_top = cur_top - 8 - 22;
      if (lay.shelf_show) {
        py = lay.shelf_y + lay.shelf_h + 6;
      }
      if (H <= 480 || py + ph + 4 > head_top || grid_now) {
        int shift = corner_inside_shift(ui, &lay);
        int left_end = lay.btn_about_x + shift + lay.btn_about_w + 8;
        int right_start = lay.btn_get_x - 8;
        if (px >= left_end && px + pw <= right_start) {
          py = H - lay.bot_h + (lay.bot_h - ph) / 2;
          note_in_bot_bar = 1;
        } else {
          py = H - lay.bot_h - ph - 6;
          if (py < lay.top_h + 2) py = lay.top_h + 2;
        }
      }
    }
    uint32_t bd = ui->note_is_error ? pal->err : (note_warn ? pal->warn : pal->line);
    uint32_t fg = ui->note_is_error ? pal->err : (note_warn ? pal->warn : pal->ink);
    dp_ui_draw_notched_box(fb, W, H, px + 2, py + 2, pw - 4, ph - 4, pal->paper, bd, 2);
    if (wrap_err) {
      (void)dp_font_draw_wrapped(fb, W, H, px + 10, py + 6, pw - 20, 2, 4, DP_FONT_SM, fg, note_str);
    } else {
      dp_font_draw_clipped(fb, W, H, px + 10, py + (ph - lh) / 2, pw - 20, DP_FONT_SM, fg, note_str);
    }
  }

  /* Centered Contextual Footer Action Bar (>=760px, non-Touch) or quiet position counter on narrow/Touch */
  if (!ins_open && !note_in_bot_bar) {
    if (lay.w >= 760 && ui->input_mode != DP_UI_INPUT_TOUCH) {
      vis_list fvl;
      int fvis_count = vis_list_collect(&fvl, ui, cat);
      render_contextual_footer(ui, cat, &lay, pal, fb, at_sys, fvl.data, fvis_count, note_in_bot_bar);
      vis_list_free(&fvl);
    } else if (!grid_now && row_total > 1 && row_pos >= 0) {
      char pos_txt[32];
      snprintf(pos_txt, sizeof pos_txt, "%d / %d", row_pos + 1, row_total);
      int ptw = dp_font_measure(DP_FONT_11_5, pos_txt);
      int shift = corner_inside_shift(ui, &lay);
      int left_end = lay.btn_about_x + shift + lay.btn_about_w + 12;
      int right_start = lay.btn_get_x - 12;
      int cx_pos = (W - ptw) / 2;
      if (cx_pos >= left_end && cx_pos + ptw <= right_start) {
        int cy_pos = lay.corner_y + dp_font_line_top(DP_FONT_11_5, lay.corner_h);
        uint32_t pcol = (row_opacity < 255) ? rgba_with_alpha(pal->dim, (uint8_t)row_opacity) : pal->dim;
        dp_font_draw(fb, W, H, cx_pos, cy_pos, DP_FONT_11_5, pcol, pos_txt);
      }
    }
  }

  if (ins_open) {
    if (parts & PAGE_BACK) render_page_back(ui, &lay, pal, fb);
  } else {
    render_corners(ui, &lay, pal, fb);
  }

  if (parts == PAGE_ALL) {
    render_corner_tooltips(ui, &lay, pal, fb);
  }
}

/* a game's page as it last stood, put in `ui` to draw it while it comes or goes, and what `ui` had */
typedef struct page_state {
  int pane;
  int selected, detail_item, extra_sel, ins_scroll, ins_is_make;
  double ins_scroll_vis;
} page_state;

static void page_state_put(dp_catalog_ui *ui, page_state *was) {
  was->pane = ui->pane;
  was->selected = ui->selected;
  was->detail_item = ui->detail_item;
  was->extra_sel = ui->extra_sel;
  was->ins_scroll = ui->ins_scroll;
  was->ins_scroll_vis = ui->ins_scroll_vis;
  was->ins_is_make = ui->ins_is_make;
  ui->pane = DP_CATALOG_VIEW_INSPECT;
  ui->selected = ui->page_game;
  ui->detail_item = ui->page_item;
  ui->extra_sel = ui->page_extra;
  ui->ins_scroll = ui->page_scroll;
  ui->ins_scroll_vis = (double)ui->page_scroll;
  ui->ins_is_make = ui->page_is_make;
}

static void page_state_back(dp_catalog_ui *ui, const page_state *was) {
  ui->pane = was->pane;
  ui->selected = was->selected;
  ui->detail_item = was->detail_item;
  ui->extra_sel = was->extra_sel;
  ui->ins_scroll = was->ins_scroll;
  ui->ins_scroll_vis = was->ins_scroll_vis;
  ui->ins_is_make = was->ins_is_make;
}

/* Tight bounding box in layer coordinates for `parts` so page_layer() avoids full-screen copies & blends. */
static void page_part_bounds(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  const catalog_layout *lay,
  int W,
  int H,
  int parts,
  const slot_box *from,
  double flown,
  int *out_x0,
  int *out_y0,
  int *out_x1,
  int *out_y1
) {
  if (parts == PAGE_ALL || !cat || ui->selected < 0 || (uint32_t)ui->selected >= cat->count) {
    *out_x0 = 0; *out_y0 = 0; *out_x1 = W; *out_y1 = H;
    return;
  }
  const dp_catalog_game *g = &cat->games[ui->selected];
  ins_layout L;
  ins_compute(ui, g, lay, &L);
  int x0 = W, y0 = H, x1 = 0, y1 = 0;
  #define GROW_BOX(ax0, ay0, ax1, ay1) do { \
    if ((ax0) < x0) x0 = (ax0); \
    if ((ay0) < y0) y0 = (ay0); \
    if ((ax1) > x1) x1 = (ax1); \
    if ((ay1) > y1) y1 = (ay1); \
  } while (0)

  if (parts & PAGE_HERO) {
    ins_layout F = L;
    if (from && L.tile_s > 0.0) {
      double sc = L.scroll_all ? L.scroll_vis : 0.0;
      double k0 = (double)from->w / L.tile_s;
      double k = k0 + (1.0 - k0) * flown;
      double fcx = (double)from->x + (double)from->w / 2.0, fcy = (double)from->y + (double)from->h / 2.0 + sc;
      double pcx = L.tile_x + L.tile_s / 2.0, pcy = L.tile_y + L.tile_h / 2.0;
      F.tile_s = L.tile_s * k;
      F.tile_h = L.tile_h * k;
      F.tile_x = fcx + (pcx - fcx) * flown - F.tile_s / 2.0;
      F.tile_y = fcy + (pcy - fcy) * flown - F.tile_h / 2.0;
    }
    double oy = L.scroll_all ? -L.scroll_vis : 0.0;
    int gcx = js_round(F.tile_x + F.tile_s / 2.0);
    int gcy = js_round(F.tile_y + F.tile_h / 2.0 + oy);
    int grx = js_round(F.tile_s * 0.82);
    int gry = js_round(F.tile_h * 0.98);
    if (grx > (DP_CATALOG_GLOW_MAX_W - 1) / 2) grx = (DP_CATALOG_GLOW_MAX_W - 1) / 2;
    if (gry > (DP_CATALOG_GLOW_MAX_H - 1) / 2) gry = (DP_CATALOG_GLOW_MAX_H - 1) / 2;
    GROW_BOX(gcx - grx - 4, gcy - gry - 4, gcx + grx + 5, gcy + gry + 5);
    GROW_BOX(js_round(F.tile_x) - 4, js_round(F.tile_y + oy) - 4,
             js_round(F.tile_x + F.tile_s) + 5, js_round(F.tile_y + F.tile_h + oy) + 5);
  }
  if (parts & PAGE_GATE) {
    double oy = L.scroll_all ? -L.scroll_vis : 0.0;
    if (!L.is_make || L.mk_can_play) {
      int gx0 = js_round(L.is_make ? L.btn_x : L.check_x) - 16;
      int gx1 = js_round((L.is_make ? L.btn_x + L.btn_w : L.check_x + L.check_w)) + 16;
      int gy0 = js_round((L.is_make ? L.btn_y : L.check_y) + oy) - 12;
      int gy1 = js_round(L.note_y + oy) + 96;
      GROW_BOX(gx0, gy0, gx1, gy1);
    }
  }
  if (parts & PAGE_WORDS) {
    if (L.scroll_all) {
      GROW_BOX(0, js_round(L.view_y), W, js_round(L.view_y + L.view_h));
    } else {
      GROW_BOX(js_round(L.text_x) - 12, js_round(L.text_y) - 4,
               js_round(L.text_x + L.text_w) + 12, js_round(L.text_y + L.text_h) + 4);
    }
  }
  if (parts & PAGE_BACK) {
    int back_y = (lay->w > DP_TOK_BP_PHONE_W && lay->h <= 500) ? (lay->h - 10 - lay->corner_h) : lay->corner_y;
    GROW_BOX(lay->btn_back_x - 8, back_y - 8, lay->btn_back_x + lay->btn_back_w + 8, back_y + lay->corner_h + 10);
  }
  #undef GROW_BOX

  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W) x1 = W;
  if (y1 > H) y1 = H;
  *out_x0 = x0; *out_y0 = y0; *out_x1 = x1; *out_y1 = y1;
}

/* Some of the page's parts over what `fb` shows, `dx` and `dy` from their place and `opacity` strong, of 255.
   Copies and composites strictly inside the part's actual bounding box instead of W*H. */
static void page_layer(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t *fb, int W, int H, int parts,
                       int dx, int dy, int opacity, const slot_box *from, double flown) {
  if (opacity <= 0 || !parts) return;
  page_state was;
  page_state_put(ui, &was);
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  int bx0 = 0, by0 = 0, bx1 = W, by1 = H;
  page_part_bounds(ui, cat, &lay, W, H, parts, from, flown, &bx0, &by0, &bx1, &by1);
  if (bx0 >= bx1 || by0 >= by1) {
    page_state_back(ui, &was);
    return;
  }

  int listed = dp_canvas_group_begin(fb);
  uint32_t *S = listed ? fb : ui->page_s;
  int bw = bx1 - bx0;
  for (int y = by0; y < by1 && !listed; y++) {
    int sy = y + dy < 0 ? 0 : (y + dy >= H ? H - 1 : y + dy);
    const uint32_t *src = fb + (size_t)sy * (size_t)W;
    uint32_t *dst = S + (size_t)y * (size_t)W;
    if (dx == 0) {
      memcpy(dst + bx0, src + bx0, (size_t)bw * sizeof(uint32_t));
    } else {
      for (int x = bx0; x < bx1; x++) {
        int sx = x + dx < 0 ? 0 : (x + dx >= W ? W - 1 : x + dx);
        dst[x] = src[sx];
      }
    }
  }
  dp_theme_palette tinted = *dp_theme_palette_for(ui->theme_mode);
  dp_mark_tint_palette(&tinted, ui->logo_colour, ui->theme_mode);
  const dp_theme_palette *pal = &tinted;
  if (parts & (PAGE_HERO | PAGE_GATE | PAGE_WORDS)) render_inspect_view(ui, cat, &lay, pal, S, parts, from, flown);
  if (parts & PAGE_BACK) render_page_back(ui, &lay, pal, S);
  page_state_back(ui, &was);

  if (listed) {
    dp_canvas_group_put(fb, bx0, by0, bw, by1 - by0, dx, dy, opacity);
    dp_canvas_group_end(fb);
    return;
  }

  uint8_t a = (uint8_t)(opacity > 255 ? 255 : opacity);
  int dst_y0 = by0 + dy; if (dst_y0 < 0) dst_y0 = 0;
  int dst_y1 = by1 + dy; if (dst_y1 > H) dst_y1 = H;
  int dst_x0 = bx0 + dx; if (dst_x0 < 0) dst_x0 = 0;
  int dst_x1 = bx1 + dx; if (dst_x1 > W) dst_x1 = W;
  for (int y = dst_y0; y < dst_y1; y++) {
    const uint32_t *src = S + (size_t)(y - dy) * (size_t)W;
    uint32_t *dst = fb + (size_t)y * (size_t)W;
    for (int x = dst_x0; x < dst_x1; x++) {
      uint32_t s = src[x - dx];
      if (s != dst[x]) dst[x] = a == 255u ? s : blend_over(dst[x], s, a);
    }
  }
}

/* where the page's game stands in the row right now, if it shows there */
static int page_card_box(dp_catalog_ui *ui, const dp_catalog *cat, slot_box *out) {
  int pane = ui->pane;
  ui->pane = DP_CATALOG_VIEW_ROW;
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  int vpos = -1;
  int vis_count = count_visible_games(ui, cat, ui->page_game, &vpos);
  int found = 0;
  if (!at_sys && ui->swap_phase == 0 && vis_count > 0 && vpos >= 0) {
    /* Confirm ui->page_game itself is visible (count_visible_games falls back to 0 if absent) */
    vis_list vl;
    if (vis_list_collect(&vl, ui, cat) > 0 && vpos < vl.count && vl.data[vpos] == ui->page_game) {
      if (is_grid_active(ui, at_sys)) {
        grid_layout gl;
        compute_grid_layout(ui, &lay, vl.count, &gl);
        int gx, gy, gw, gh;
        grid_card_rect(&gl, vpos, &gx, &gy, &gw, &gh);
        out->x = gx;
        out->y = gl.band_y0 + gy;
        out->w = gw;
        out->h = gl.art_h + 4;
        out->bz = 2;
      } else {
        slot_place(&lay, vpos, ui->cam_x, out);
        out->x += bump_shift(ui, &lay);
      }
      found = 1;
    }
    vis_list_free(&vl);
  }
  ui->pane = pane;
  return found;
}

void dp_catalog_ui_render(dp_catalog_ui *ui, const dp_catalog *cat, dp_frame *out_frame) {
  if (!ui) return;
  clamp_state(ui, cat);

  uint32_t *fb = NULL;
  int W = 0, H = 0;
  canvas_dims(ui, &fb, &W, &H);
  int listed = dp_canvas_begin(fb, W, H);

  /* the page coming or going is put together from layers, which need two more pictures the size of the window */
  int moving = ui->page_phase != 0 && ui->managed_allocs && cat && ui->page_game >= 0 && (uint32_t)ui->page_game < cat->count;
  if (moving && !listed && ui->page_cap_px < W * H) {
    uint32_t *a = (uint32_t *)realloc(ui->page_a, (size_t)W * (size_t)H * sizeof(uint32_t));
    if (a) ui->page_a = a;
    uint32_t *sb = (uint32_t *)realloc(ui->page_s, (size_t)W * (size_t)H * sizeof(uint32_t));
    if (sb) ui->page_s = sb;
    if (a && sb) ui->page_cap_px = W * H;
    else moving = 0;
  }

  if (!moving) {
    render_scene(ui, cat, fb, W, H, PAGE_ALL, -1);
  } else {
    int calm = (ui->motion == DP_MOTION_CALM);
    slot_box card;
    int flying = !calm && page_card_box(ui, cat, &card);
    /* the menu's parts fade on the page's `ease`, which starts from whichever end it is leaving */
    double m = calm ? (double)ui->menu_level
      : (ui->pane == DP_CATALOG_VIEW_INSPECT ? 1.0 - ease_css(1.0 - (double)ui->menu_level) : ease_css((double)ui->menu_level));
    int pane = ui->pane;

    /* the menu, without the card whose picture is in the air, and the page's own ground over it */
    if (m > 0.0) {
      ui->pane = DP_CATALOG_VIEW_ROW;
      render_scene(ui, cat, fb, W, H, PAGE_ALL, flying ? ui->page_game : -1);
      ui->pane = pane;
    }
    if (m < 1.0) {
      uint32_t *ground = m > 0.0 && !listed ? ui->page_a : fb;
      if (listed && m > 0.0) (void)dp_canvas_keep(fb, 0, 0, W, H);
      page_state was;
      page_state_put(ui, &was);
      render_scene(ui, cat, ground, W, H, 0, -1);
      page_state_back(ui, &was);
      if (listed && m > 0.0) {
        dp_canvas_mix(fb, 0, 0, W, H, (int)(m * 255.0 + 0.5));
        dp_canvas_drop(fb);
      } else if (m > 0.0) {
        uint8_t a = (uint8_t)(m * 255.0 + 0.5);
        size_t n = (size_t)W * (size_t)H;
        for (size_t i = 0; i < n; i++) {
          if (fb[i] != ground[i]) fb[i] = blend_over(ground[i], fb[i], a);
        }
      }
    }

    if (calm) {
      /* Calm: the page fades as one, in 160 ms and out in 120 */
      double o = ui->page_phase == 1
        ? (double)ui->page_ms / (double)PAGE_CALM_IN_MS
        : 1.0 - (double)ui->page_ms / (double)PAGE_CALM_OUT_MS;
      page_layer(ui, cat, fb, W, H, PAGE_ALL, 0, 0, (int)(ins_clamp(o, 0.0, 1.0) * 255.0 + 0.5), NULL, 1.0);
    } else {
      if (flying) {
        page_layer(ui, cat, fb, W, H, PAGE_HERO, 0, 0, 255, &card, page_hero_level(ui));
      } else if (ui->page_phase == 1) {
        page_layer(ui, cat, fb, W, H, PAGE_HERO, 0, 0, 255, NULL, 1.0);
      } else if (ui->page_ms < PAGE_PART_OUT_MS) {
        /* the row has moved on: the picture fades where it is (heroBack()) */
        page_layer(ui, cat, fb, W, H, PAGE_HERO, 0, 0,
                   (int)(255.0 * (1.0 - (double)ui->page_ms / (double)PAGE_PART_OUT_MS) + 0.5), NULL, 1.0);
      }
      static const int part[3] = { PAGE_WORDS, PAGE_GATE, PAGE_BACK };
      for (int i = 0; i < 3; i++) {
        int o, dx, dy;
        page_part_place(ui, W, H, i, &o, &dx, &dy);
        page_layer(ui, cat, fb, W, H, part[i], dx, dy, o, NULL, 1.0);
      }
    }
  }

  if (ui->pane == DP_CATALOG_VIEW_ROW && ui->osk.open) {
    catalog_layout olay;
    compute_layout(ui, cat, &olay);
    dp_theme_palette tinted = *dp_theme_palette_for(ui->theme_mode);
    dp_mark_tint_palette(&tinted, ui->logo_colour, ui->theme_mode);
    dp_osk_ui_render(&ui->osk, fb, W, H, olay.h - olay.bot_h - 6, ui->input_mode, &tinted);
  }

  if (ui->quit_confirm_open) {
    dp_theme_palette tinted = *dp_theme_palette_for(ui->theme_mode);
    dp_mark_tint_palette(&tinted, ui->logo_colour, ui->theme_mode);
    render_quit_confirm(ui, &tinted, fb, W, H);
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = W;
    out_frame->height = H;
    out_frame->stride_pixels = W;
  }
}

static void toggle_extra_action(
  dp_catalog_ui *ui,
  dp_catalog_game *g,
  int extra_idx,
  dp_profile *profile
) {
  if (!ui || !g || extra_idx < 0 || (uint32_t)extra_idx >= g->extra_count) return;
  char msg[256];
  if (dp_catalog_toggle_extra(g, (uint32_t)extra_idx, profile, msg, sizeof msg)) {
    ui->last_sound = g->extras[extra_idx].enabled ? DP_UI_SND_ON : DP_UI_SND_OFF;
    dp_catalog_ui_set_note(ui, msg, 0);
  } else {
    ui->last_sound = DP_UI_SND_EMPTY;
    dp_catalog_ui_set_note(ui, msg[0] ? msg : "Extra unavailable.", 1);
  }
}

static void switch_carousel_tab(dp_catalog_ui *ui, const dp_catalog *cat, int next_tab, int dir) {
  next_tab = next_tab ? 1 : 0;
  if (next_tab == ui->tab_idx) return;
  int old = ui->tab_idx ? 1 : 0;
  ui->tab_sys_sel[old] = ui->sys_sel;
  ui->tab_sel[old] = ui->selected;
  snprintf(ui->tab_level[old], sizeof ui->tab_level[old], "%.23s",
           ui->in_system_view ? ui->filter_console : "");
  /* L or R turned it, so that key is pressed for a moment (press()); a tab picked straight away presses neither */
  if (dir != 0) ui->shoulder_ms[dir > 0 ? 1 : 0] = 1u;
  if (dir == 0) dir = (next_tab > old) ? 1 : -1;
  ui->tab_from = old;
  ui->tab_idx = next_tab;
  ui->tab_anim_offset = (float)dir;
  ui->tab_dir = ui->tab_anim_offset;
  ui->tab_ms = 0u;
  ui->pane = DP_CATALOG_VIEW_ROW;
  ui->shelf_focused = 0;
  ui->grid_scroll = 0;
  ui->grid_scroll_vis = 0.0;
  if (ui->in_system_view) {
    /* keep the picked system if the other tab has games for it; otherwise return to systems */
    if (count_visible_games(ui, cat, -1, NULL) == 0 && !ui->search_query[0]) {
      ui->in_system_view = 0;
      ui->filter_console[0] = '\0';
    }
  }
  const char *cur_level = ui->in_system_view ? ui->filter_console : "";
  if (strcmp(ui->tab_level[next_tab], cur_level) == 0) {
    ui->sys_sel = ui->tab_sys_sel[next_tab];
    ui->selected = ui->tab_sel[next_tab];
  } else {
    ui->sys_sel = 0;
    ui->selected = 0;
  }
  clamp_state(ui, cat);
  /* Sync filter_idx against real consoles on the active tab instead of clobbering with tab_idx */
  ui->filter_idx = 0;
  if (ui->in_system_view && ui->filter_console[0]) {
    console_entry sys_tmp[MAX_FILTER_CONSOLES];
    int sc_tmp = collect_systems(ui, cat, sys_tmp);
    int real_k = 0;
    for (int i = 0; i < sc_tmp; i++) {
      if (strcmp(sys_tmp[i].id, "_start") == 0) continue;
      real_k++;
      if (ci_eq_s(sys_tmp[i].id, ui->filter_console)) {
        ui->filter_idx = real_k;
        ui->sys_sel = i;
        break;
      }
    }
  }
  ui->cam_x = 0.0f;
  {
    catalog_layout lay;
    compute_layout(ui, cat, &lay);
    console_entry systems[MAX_FILTER_CONSOLES];
    int sys_count = 0;
    if (is_at_systems_level(ui, cat, systems, &sys_count)) {
      ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
    } else {
      int vpos = 0;
      (void)count_visible_games(ui, cat, ui->selected, &vpos);
      if (vpos < 0) vpos = 0;
      ui->cam_x = (float)vpos * (float)lay.card_step;
    }
  }
  ui->last_sound = (dir > 0) ? DP_UI_SND_FILTER_NEXT : DP_UI_SND_FILTER_PREV;
}

static void cycle_tab_or_console(dp_catalog_ui *ui, const dp_catalog *cat) {
  console_entry systems[MAX_FILTER_CONSOLES];
  int sc = collect_systems(ui, cat, systems);
  int real_idx[MAX_FILTER_CONSOLES];
  int real_sc = 0;
  int cur_real = 0;
  for (int i = 0; i < sc; i++) {
    if (strcmp(systems[i].id, "_start") == 0) continue;
    real_idx[real_sc] = i;
    if (ui->in_system_view && ui->filter_console[0] && ci_eq_s(systems[i].id, ui->filter_console)) {
      cur_real = real_sc + 1;
    }
    real_sc++;
  }
  if (real_sc <= 0) {
    ui->filter_idx = 0;
    ui->in_system_view = 0;
    ui->filter_console[0] = '\0';
    return;
  }
  int next = (cur_real + 1) % (real_sc + 1);
  ui->filter_idx = next;
  if (next == 0) {
    ui->in_system_view = 0;
    ui->filter_console[0] = '\0';
  } else {
    int si = real_idx[next - 1];
    ui->in_system_view = 1;
    ui->sys_sel = si;
    snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", systems[si].id);
    ui->selected = systems[si].first_game_idx;
  }
  ui->pane = DP_CATALOG_VIEW_ROW;
  ui->cam_x = 0.0f;
  clamp_state(ui, cat);
  ui->last_sound = DP_UI_SND_MOVE;
}

/* ---------- A game's page: what a press does ---------- */

/* the part of the screen a stop's side of the page is cut to */
static void ins_room(const ins_layout *L, int kind, double *top, double *bottom) {
  if (L->scroll_all || kind == STOP_OWN || kind == STOP_PLAY || kind == STOP_MK_PLAY) {
    *top = L->view_y;
    *bottom = L->view_y + L->view_h;
  } else {
    *top = L->text_y;
    *bottom = L->text_y + L->text_h;
  }
}

/* which stop a click lands on, or -1 */
static int ins_hit(const dp_catalog_ui *ui, const ins_layout *L, const dp_catalog_game *g,
                   const ins_stop *stops, int nstops, int mx, int my) {
  double top, bottom;
  for (int i = 0; i < nstops; i++) {
    ins_room(L, stops[i].kind, &top, &bottom);
    if (my < top || my >= bottom) continue;
    double dy = ins_dy(L, stops[i].kind);
    if (stops[i].kind == STOP_MK_GUIDE) {
      double y1 = L->mk_guide_y + dy;
      if (mx >= L->mk_guide_x && mx < L->mk_guide_x + L->mk_guide_w && my >= y1 && my < y1 + 22.0) return i;
      if (L->mk_guide2_w > 0.0) {
        double y2 = L->mk_guide2_y + dy;
        if (mx >= L->mk_guide2_x && mx < L->mk_guide2_x + L->mk_guide2_w && my >= y2 && my < y2 + 22.0) return i;
      }
      continue;
    }
    double x, y, bw, bh;
    if (!ins_stop_box(ui, L, g, stops[i], &x, &y, &bw, &bh)) continue;
    /* the box to tick takes its words too, as a label does, and a link its whole line */
    if (stops[i].kind == STOP_OWN) { x = L->check_x; y = L->check_y; bw = L->check_w; bh = L->check_h; }
    if (stops[i].kind == STOP_LINK || stops[i].kind == STOP_FACT_LINK ||
        stops[i].kind == STOP_PREVIEW || stops[i].kind == STOP_SOURCE || stops[i].kind == STOP_LEAD ||
        stops[i].kind == STOP_GP_EVID || stops[i].kind == STOP_MK_TALK) {
      y -= 3.0;
      bh = 20.0;
    } else if (stops[i].kind == STOP_GP_PART || stops[i].kind == STOP_BUILT_KIT || stops[i].kind == STOP_BUILT_SOURCE) {
      y -= 3.0;
      bh += 6.0;
    }
    y += dy;
    if (mx >= x && mx < x + bw && my >= y && my < y + bh) return i;
  }
  return -1;
}

/* Clicks on nested links inside expanded Gameplay proven (recordings/evidence) or Built with (kit/sources) */
static int ins_hit_detail_link(
  const ins_layout *L,
  const dp_catalog_ui *ui,
  const dp_catalog_game *g,
  int mx,
  int my,
  char *out_url,
  size_t out_url_sz
) {
  if (!L->has_progress || !out_url || out_url_sz == 0u) return 0;
  double top, bottom;
  ins_room(L, STOP_GP_TOGGLE, &top, &bottom);
  if ((double)my < top || (double)my >= bottom) return 0;
  int doc_y = my + js_round(L->scroll_vis);
  out_url[0] = '\0';
  if (ui->ins_parts_open) {
    const dp_proof_version *v = L->is_make ? (g->version_count > 0u ? &g->versions[0] : NULL) : ins_active_version(ui, g);
    if (ins_parts_content(g, v, L->in_x, L->prog_gp_y + 36.0, L->in_w,
                          NULL, 0, 0, NULL, mx, doc_y, out_url, out_url_sz, NULL) < 0.0 && out_url[0]) {
      return 1;
    }
  }
  if (L->is_make && ui->ins_others_open) {
    for (uint32_t vi = 1u; vi < g->version_count && vi < DP_PROOF_MAX_VERSIONS; vi++) {
      if ((ui->ins_other_parts_mask & (1u << vi)) != 0u) {
        if (ins_parts_content(g, &g->versions[vi], L->in_x, L->mk_ogp_y[vi] + 36.0, L->in_w,
                              NULL, 0, 0, NULL, mx, doc_y, out_url, out_url_sz, NULL) < 0.0 && out_url[0]) {
          return 1;
        }
      }
    }
  }
  if (!L->is_make && ui->ins_built_open) {
    if (ins_built_content(g, L->in_x, L->prog_built_y + 20.0, L->in_w, NULL, 0, 0, NULL,
                          mx, doc_y, NULL, NULL, out_url, out_url_sz, NULL) < 0.0 && out_url[0]) {
      return 1;
    }
  }
  return 0;
}

/* the picked extra's switch (including disabled switches so clicking them explains what copy is needed) */
static int ins_hit_switch(const ins_layout *L, const dp_catalog_ui *ui, const dp_catalog_game *g, int mx, int my) {
  if (!L->has_extras || ui->extra_sel < 0 || (uint32_t)ui->extra_sel >= g->extra_count) return 0;
  ins_stop s = { STOP_SWITCH, 0, 0 };
  double x, y, bw, bh, top, bottom;
  if (!ins_stop_box(ui, L, g, s, &x, &y, &bw, &bh)) return 0;
  y += ins_dy(L, STOP_SWITCH);
  ins_room(L, STOP_SWITCH, &top, &bottom);
  if (my < top || my >= bottom) return 0;
  return mx >= x && mx < x + bw && my >= y && my < y + bh;
}

/* moves the page the least it takes to show the whole stop, as scrollIntoView({ block: 'nearest' }) does */
static void ins_show_stop(dp_catalog_ui *ui, const ins_layout *L, const dp_catalog_game *g, ins_stop s) {
  if (!L->scroll_all && (s.kind == STOP_OWN || s.kind == STOP_PLAY || s.kind == STOP_MK_PLAY)) return;
  double x, y, bw, bh, top, bottom;
  if (!ins_stop_box(ui, L, g, s, &x, &y, &bw, &bh)) return;
  ins_room(L, s.kind, &top, &bottom);
  /* Pad 8px past fade_top/fade_bottom so 2px focus outlines (offset 4 + thick 2 + 2px air) never clip into fades */
  const double pad = (double)(DP_TOK_FOCUS_OFFSET + DP_TOK_FOCUS_THICK + 2);
  if (L->faded && !L->scroll_all && s.kind != STOP_OWN && s.kind != STOP_PLAY && s.kind != STOP_MK_PLAY &&
      bottom - top > L->fade_top + L->fade_bottom + bh + pad * 2.0) {
    top += L->fade_top + pad;
    bottom -= L->fade_bottom + pad;
  } else if (bottom - top > bh + pad * 2.0) {
    top += pad;
    bottom -= pad;
  }
  double scroll = (double)L->scroll;
  if (y - scroll < top) scroll = y - top;
  else if (y + bh - scroll > bottom) scroll = y + bh - bottom;
  int next = (int)floor(scroll + 0.5);
  if (next < 0) next = 0;
  if (next > L->max_scroll) next = L->max_scroll;
  if (next != ui->ins_scroll) {
    ui->ins_scroll = next;
    ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
    if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)next;
  }
}

/* Recomputes layout after expanding a fold and scrolls minimally so the summary + first revealed rows clear fade_bottom. */
static void ins_reveal_fold(dp_catalog_ui *ui, const dp_catalog_game *g, const catalog_layout *lay, ins_stop s) {
  if (!ui || !g || !lay) return;
  int saved_dir = ui->mk_others_dir;
  ui->mk_others_dir = 0;
  ins_layout L2;
  ins_compute(ui, g, lay, &L2);
  ui->mk_others_dir = saved_dir;

  double x = 0.0, y = 0.0, bw = 0.0, bh = 0.0;
  if (!ins_stop_box(ui, &L2, g, s, &x, &y, &bw, &bh)) return;
  double reveal_h = bh;
  if (s.kind == STOP_GP_TOGGLE) reveal_h = L2.prog_gp_h;
  else if (s.kind == STOP_BUILT_TOGGLE) reveal_h = L2.prog_built_h;
  else if (s.kind == STOP_MK_OTHERS) reveal_h = L2.mk_others_h;
  else if (s.kind == STOP_MK_OTHER_GP && s.index >= 1 && (uint32_t)s.index < DP_PROOF_MAX_VERSIONS) {
    reveal_h = L2.mk_ogp_h[s.index];
  }
  double want_h = (reveal_h < bh + 96.0) ? reveal_h : (bh + 96.0);
  double top, bottom;
  ins_room(&L2, s.kind, &top, &bottom);
  const double pad = (double)(DP_TOK_FOCUS_OFFSET + DP_TOK_FOCUS_THICK + 2);
  if (L2.faded && !L2.scroll_all && bottom - top > L2.fade_top + L2.fade_bottom + bh + pad * 2.0) {
    top += L2.fade_top + pad;
    bottom -= L2.fade_bottom + pad;
  } else if (bottom - top > bh + pad * 2.0) {
    top += pad;
    bottom -= pad;
  }
  if (want_h > bottom - top) want_h = bottom - top;
  double scroll = (double)L2.scroll;
  if (y + want_h - scroll > bottom) scroll = y + want_h - bottom;
  if (y - scroll < top) scroll = y - top;
  int next = (int)floor(scroll + 0.5);
  if (next < 0) next = 0;
  if (next > L2.max_scroll) next = L2.max_scroll;
  if (saved_dir == 1) {
    ui->ins_reveal_scroll = next;
  } else if (next != ui->ins_scroll) {
    ui->ins_scroll = next;
    ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
    if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)next;
  }
}

/* Enter, A or a click on a stop */
static int ins_press(dp_catalog_ui *ui, const catalog_layout *lay, const ins_layout *L,
                     dp_catalog_game *g, ins_stop s, dp_profile *profile) {
  switch (s.kind) {
    case STOP_OWN:
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_COPIES;
    case STOP_PLAY:
      if (!g->copies_ready) {
        ui->last_sound = DP_UI_SND_EMPTY;
        if (ui->motion != DP_MOTION_CALM) ui->nudge_ms = 1u;
        dp_catalog_ui_set_note(ui, "Tick the box above first.", 0);
        return DP_CATALOG_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_PLAY;
    case STOP_EXTRA:
      if (ui->extra_sel != s.index && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
      ui->extra_sel = s.index;
      toggle_extra_action(ui, g, s.index, profile);
      return DP_CATALOG_ACT_NONE;
    case STOP_TROPHIES:
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_ACHIEVEMENTS;
    case STOP_FACT_LINK:
      if (L && s.index >= 0 && s.index < L->fact_count && L->facts[s.index].href) {
        snprintf(ui->open_url, sizeof ui->open_url, "%s", L->facts[s.index].href);
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      return DP_CATALOG_ACT_NONE;
    case STOP_LINK:
      if (s.index < 0 || s.index >= INS_LINKS) return DP_CATALOG_ACT_NONE;
      ui->last_sound = DP_UI_SND_SELECT;
      return INS_LINK_ACT[s.index];
    case STOP_GP_TOGGLE:
      /* its arrow turns in 0.2 s on `ease`, Calm motion too (.parts summary::before) */
      turn_start(&ui->turn_parts, ui->ins_parts_open, DP_TOK_MS_FOLD_TURN, ease_css, 0);
      ui->ins_parts_open = !ui->ins_parts_open;
      ui->last_sound = DP_UI_SND_TICK;
      if (ui->ins_parts_open) ins_reveal_fold(ui, g, lay, s);
      return DP_CATALOG_ACT_NONE;
    case STOP_GP_PART:
    case STOP_GP_EVID: {
      const dp_proof_version *ver = NULL;
      double base_y = L->prog_gp_y + 36.0;
      if (L->is_make && s.sub >= 1 && (uint32_t)s.sub < g->version_count && (uint32_t)s.sub < DP_PROOF_MAX_VERSIONS) {
        ver = &g->versions[s.sub];
        base_y = L->mk_ogp_y[s.sub] + 36.0;
      } else {
        ver = L->is_make ? (g->version_count > 0u ? &g->versions[0] : NULL) : ins_active_version(ui, g);
      }
      ins_link_query q;
      memset(&q, 0, sizeof q);
      q.want_kind = (s.kind == STOP_GP_PART) ? 1 : 2;
      q.want_idx = s.index;
      q.out_url = ui->open_url;
      q.out_url_sz = sizeof ui->open_url;
      ui->open_url[0] = '\0';
      (void)ins_parts_content(g, ver, L->in_x, base_y, L->in_w, NULL, 0, 0, NULL, -1, -1, NULL, 0u, &q);
      if (q.found && ui->open_url[0]) {
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      return DP_CATALOG_ACT_NONE;
    }
    case STOP_PREVIEW:
      if (g->preview_url[0]) {
        snprintf(ui->open_url, sizeof ui->open_url, "%s", g->preview_url);
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      return DP_CATALOG_ACT_NONE;
    case STOP_BUILT_TOGGLE:
      turn_start(&ui->turn_built, ui->ins_built_open, DP_TOK_MS_FOLD_TURN, ease_css, 0);
      ui->ins_built_open = !ui->ins_built_open;
      ui->last_sound = DP_UI_SND_TICK;
      if (ui->ins_built_open) ins_reveal_fold(ui, g, lay, s);
      return DP_CATALOG_ACT_NONE;
    case STOP_BUILT_KIT:
    case STOP_BUILT_SOURCE: {
      ins_link_query q;
      memset(&q, 0, sizeof q);
      q.want_kind = (s.kind == STOP_BUILT_KIT) ? 3 : 4;
      q.want_idx = s.index;
      q.out_url = ui->open_url;
      q.out_url_sz = sizeof ui->open_url;
      ui->open_url[0] = '\0';
      (void)ins_built_content(g, L->in_x, L->prog_built_y + 20.0, L->in_w, NULL, 0, 0, NULL,
                              -1, -1, NULL, NULL, NULL, 0u, &q);
      if (q.found && ui->open_url[0]) {
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      return DP_CATALOG_ACT_NONE;
    }
    case STOP_SOURCE:
      snprintf(ui->open_url, sizeof ui->open_url, "%s/tree/main/games/%s", DP_SOURCE_URL, g->game_id);
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_CATALOG_ACT_OPEN_URL;
    case STOP_LANG:
      if (s.index >= 0 && (uint32_t)s.index < g->version_count && s.index != ui->ins_lang_idx) {
        /* Progress glides from the numbers the version it showed has to the picked one's; a new pick ends the glide
           before it, and with Calm motion they change at once */
        const dp_proof_version *was = ins_active_version(ui, g);
        ui->lang_from[0] = was ? was->ported : g->ported;
        ui->lang_from[1] = was ? was->gameplay : g->gameplay;
        ui->lang_glide_ms = ui->motion == DP_MOTION_CALM ? 0u : 1u;
        ui->ins_lang_idx = s.index;
        /* Keep focus anchored to the newly selected version pill even if expanded Gameplay proven stop count changed */
        ins_stop next_stops[INS_MAX_STOPS];
        int nn = ins_stops(ui, g, next_stops);
        for (int si = 0; si < nn; si++) {
          if (next_stops[si].kind == STOP_LANG && next_stops[si].index == s.index) {
            ui->detail_item = si;
            break;
          }
        }
        ui->last_sound = DP_UI_SND_TICK;
      }
      return DP_CATALOG_ACT_NONE;
    case STOP_LEAD:
      if (g->lead[0]) {
        snprintf(ui->open_url, sizeof ui->open_url, "https://github.com/%s", g->lead);
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      return DP_CATALOG_ACT_NONE;
    case STOP_MK_PLAY:
      ui->ins_is_make = 0;
      ui->detail_item = (g && g->copies_ready) ? 1 : 0;
      ui->ins_last_left_stop = ui->detail_item;
      ui->ins_last_right_stop = -1;
      ui->ins_scroll = 0;
      ui->ins_scroll_vis = 0.0;
      ui->ins_scroll_thumb_ms = 0u;
      ui->ins_reveal_scroll = -1;
      ui->ins_parts_open = 0;
      ui->ins_built_open = 0;
      ui->ins_lang_idx = 0;
      ui->lang_glide_ms = 0u;
      memset(&ui->turn_parts, 0, sizeof ui->turn_parts);
      memset(&ui->turn_built, 0, sizeof ui->turn_built);
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_CATALOG_ACT_NONE;
    case STOP_MK_COPY:
      snprintf(ui->copy_text, sizeof ui->copy_text, "Set up %s and help me make %s.", DP_CODE_URL, g->title);
      ui->ins_copied_ms = 1800u;
      ui->last_sound = DP_UI_SND_ON;
      return DP_CATALOG_ACT_COPY_TEXT;
    case STOP_MK_TALK:
      if (g->issue > 0) snprintf(ui->open_url, sizeof ui->open_url, "%s/issues/%d", DP_SOURCE_URL, g->issue);
      else snprintf(ui->open_url, sizeof ui->open_url, "%s/issues", DP_SOURCE_URL);
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_CATALOG_ACT_OPEN_URL;
    case STOP_MK_GUIDE:
      snprintf(ui->open_url, sizeof ui->open_url, "%s", DP_MAKE_GUIDE_URL);
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_CATALOG_ACT_OPEN_URL;
    case STOP_MK_OTHERS:
      /* its arrow turns with the glide, over the time a view's part comes in, and at once with Calm motion
         (.mk-others[data-glide] > summary svg) */
      turn_start(&ui->turn_others, ui->ins_others_open, DP_TOK_MS_VIEW_PART_IN, ease_glide, ui->motion == DP_MOTION_CALM);
      ui->ins_others_open = !ui->ins_others_open;
      if (ui->motion == DP_MOTION_CALM) {
        ui->mk_others_dir = 0;
        ui->mk_others_ms = 0u;
      } else {
        ui->mk_others_dir = ui->ins_others_open ? 1 : -1;
        ui->mk_others_ms = 1u;
      }
      ui->last_sound = DP_UI_SND_TICK;
      /* Auto-scroll on keyboard/pad expand; preserve exact pointer position on mouse click (parity.mjs double-click) */
      if (ui->ins_others_open && ui->keyed) ins_reveal_fold(ui, g, lay, s);
      else ui->ins_reveal_scroll = -1;
      return DP_CATALOG_ACT_NONE;
    case STOP_MK_OTHER_GP:
      if (s.index >= 1 && (uint32_t)s.index < DP_PROOF_MAX_VERSIONS) {
        int was_open = (ui->ins_other_parts_mask & (1u << (unsigned)s.index)) != 0u;
        turn_start(&ui->turn_other_parts[s.index], was_open, DP_TOK_MS_FOLD_TURN, ease_css, 0);
        ui->ins_other_parts_mask ^= (1u << (unsigned)s.index);
        ui->last_sound = DP_UI_SND_TICK;
        if (!was_open) ins_reveal_fold(ui, g, lay, s);
      }
      return DP_CATALOG_ACT_NONE;
    default:
      return DP_CATALOG_ACT_NONE;
  }
}

static int is_continue_direct_launch(const dp_catalog_ui *ui, const dp_catalog_game *g) {
  return (ui && g && ui->tab_idx == 0 && !ui->search_active &&
          ui->shelf == DP_CATALOG_SHELF_CONTINUE && g->copies_ready) ? 1 : 0;
}

static void focus_shelf_strip(dp_catalog_ui *ui, const catalog_layout *lay) {
  if (!ui || !lay || !lay->shelf_show) return;
  ui->shelf_focused = 1;
  ui->shelf_focus_idx = 0;
  for (int i = 0; i < lay->shelf_seg_count; i++) {
    if (lay->shelf_ids[i] == ui->shelf) {
      ui->shelf_focus_idx = i;
      break;
    }
  }
  ui->last_sound = DP_UI_SND_MOVE;
}

static void activate_shelf_stop(dp_catalog_ui *ui, const dp_catalog *cat, const catalog_layout *lay, int stop_idx) {
  if (!ui || !lay || !lay->shelf_show) return;
  if (stop_idx >= 0 && stop_idx < lay->shelf_seg_count) {
    dp_catalog_shelf target = lay->shelf_ids[stop_idx];
    int changed = (ui->shelf != target) || ui->in_system_view || ui->filter_console[0];
    ui->shelf = target;
    ui->shelf_user_picked = 1;
    ui->in_system_view = 0;
    ui->filter_console[0] = '\0';
    ui->filter_idx = 0;
    ui->grid_scroll = 0;
    ui->grid_scroll_vis = 0.0;
    ui->cam_x = 0.0f;
    clamp_state(ui, cat);
    if (target == DP_CATALOG_SHELF_SYSTEMS) {
      ui->cam_x = (float)ui->sys_sel * (float)lay->card_step;
    }
    ui->cam_from = ui->cam_to = ui->cam_last = ui->cam_x;
    ui->last_sound = changed ? DP_UI_SND_SELECT : DP_UI_SND_TICK;
  } else if (lay->shelf_has_right && stop_idx == lay->shelf_seg_count) {
    dp_catalog_sort cur = effective_sort_mode(ui);
    ui->sort_mode = (dp_catalog_sort)(((int)cur + 1) % 4);
    ui->sort_user_picked = 1;
    ui->grid_scroll = 0;
    ui->grid_scroll_vis = 0.0;
    clamp_state(ui, cat);
    ui->last_sound = DP_UI_SND_TOGGLE;
  } else if (lay->shelf_has_right && stop_idx == lay->shelf_seg_count + 1) {
    ui->grid_mode = ui->grid_mode ? 0 : 1;
    ui->grid_scroll = 0;
    ui->grid_scroll_vis = 0.0;
    if (ui->grid_mode) {
      vis_list vl;
      int vc = vis_list_collect(&vl, ui, cat);
      int vp = find_visible_pos(vl.data, vc, ui->selected);
      if (vp >= 0) grid_ensure_visible(ui, lay, vc, vp);
      vis_list_free(&vl);
    }
    ui->last_sound = DP_UI_SND_TOGGLE;
  }
}

static int toggle_favorite_game(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  int game_idx,
  int *out_game_index
) {
  if (!ui || !cat || game_idx < 0 || (uint32_t)game_idx >= cat->count) return DP_CATALOG_ACT_NONE;
  const dp_catalog_game *g = &cat->games[game_idx];
  dp_catalog_game_meta *m = ensure_game_meta_mut(ui, g);
  int next_fav = 1;
  if (m) {
    m->favorite = m->favorite ? 0 : 1;
    next_fav = m->favorite;
  }
  if (out_game_index) *out_game_index = game_idx;
  ui->last_sound = next_fav ? DP_UI_SND_ON : DP_UI_SND_OFF;
  if (ui->pane == DP_CATALOG_VIEW_ROW && ui->tab_idx == 0 && ui->shelf == DP_CATALOG_SHELF_FAVORITES) {
    clamp_state(ui, cat);
  }
  return DP_CATALOG_ACT_TOGGLE_FAVORITE;
}

static void open_search_view(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui || ui->search_active) return;
  ui->pre_search_in_sys = ui->in_system_view;
  ui->pre_search_sys_sel = ui->sys_sel;
  ui->pre_search_selected = ui->selected;
  snprintf(ui->pre_search_filter, sizeof ui->pre_search_filter, "%.23s", ui->filter_console);
  ui->search_active = 1;
  ui->search_in_results = 0;
  ui->shelf_focused = 0;
  ui->osk_manual_toggle = 0;
  ui->osk_had_input = 0;
  ui->pane = DP_CATALOG_VIEW_ROW;
  sync_osk_state(ui);
  clamp_state(ui, cat);
}

static void close_search_view(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui) return;
  int had_query = ui->search_query[0] != '\0';
  int vis_count = count_visible_games(ui, cat, -1, NULL);
  const dp_catalog_game *picked = (vis_count > 0 && cat && ui->selected >= 0 && (uint32_t)ui->selected < cat->count)
    ? &cat->games[ui->selected]
    : NULL;
  ui->search_active = 0;
  ui->search_in_results = 0;
  ui->search_query[0] = '\0';
  ui->shelf_focused = 0;
  ui->osk_manual_toggle = 0;
  ui->osk_had_input = 0;
  sync_osk_state(ui);
  if (had_query && picked && picked->console_id[0]) {
    if (ui->tab_idx == 0 && ui->shelf != DP_CATALOG_SHELF_SYSTEMS) {
      vis_list vl;
      int vc = vis_list_collect(&vl, ui, cat);
      int found = 0;
      for (int i = 0; i < vc; i++) {
        if (vl.data[i] == ui->selected) { found = 1; break; }
      }
      vis_list_free(&vl);
      if (!found) ui->shelf = DP_CATALOG_SHELF_SYSTEMS;
    }
    if (ui->tab_idx != 0 || ui->shelf == DP_CATALOG_SHELF_SYSTEMS) {
      if (!ui->in_system_view || !ci_eq_s(ui->filter_console, picked->console_id)) {
        ui->in_system_view = 1;
        snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", picked->console_id);
        console_entry systems[MAX_FILTER_CONSOLES];
        int sys_count = collect_systems(ui, cat, systems);
        for (int si = 0; si < sys_count; si++) {
          if (ci_eq_s(systems[si].id, picked->console_id)) {
            ui->sys_sel = si;
            break;
          }
        }
      }
    }
  } else {
    /* Restore pre-search level when closing an empty or unmatched search */
    ui->in_system_view = ui->pre_search_in_sys;
    ui->sys_sel = ui->pre_search_sys_sel;
    ui->selected = ui->pre_search_selected;
    snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", ui->pre_search_filter);
  }
  clamp_state(ui, cat);
}

/* a game's page opens at its top: Play when copies are ready, otherwise the box to tick (or Make page on Make tab) */
static void open_inspect(dp_catalog_ui *ui, const dp_catalog *cat) {
  const dp_catalog_game *g = (cat && ui->selected >= 0 && (uint32_t)ui->selected < cat->count)
    ? &cat->games[ui->selected]
    : NULL;
  ui->pane = DP_CATALOG_VIEW_INSPECT;
  ui->shelf_focused = 0;
  ui->osk_manual_toggle = 0;
  dp_osk_ui_set_open(&ui->osk, 0, ui->motion);
  ui->ins_is_make = (ui->tab_idx == 1) ? 1 : 0;
  ui->detail_item = (!ui->ins_is_make && g && g->copies_ready) ? 1 : 0;
  ui->ins_last_left_stop = (!ui->ins_is_make || (g && (g->module_path[0] || g->ported > 0))) ? ui->detail_item : -1;
  ui->ins_last_right_stop = -1;
  ui->extra_sel = 0;
  ui->ins_scroll = 0;
  ui->ins_scroll_vis = 0.0;
  ui->ins_scroll_thumb_ms = 0u;
  ui->ins_reveal_scroll = -1;
  ui->ins_parts_open = 0;
  ui->ins_built_open = 0;
  ui->ins_others_open = 0;
  ui->ins_other_parts_mask = 0u;
  ui->ins_copied_ms = 0u;
  ui->ins_lang_idx = 0;
  ui->lang_glide_ms = 0u;
  memset(&ui->turn_parts, 0, sizeof ui->turn_parts);
  memset(&ui->turn_built, 0, sizeof ui->turn_built);
  memset(&ui->turn_others, 0, sizeof ui->turn_others);
  memset(&ui->copy_icon, 0, sizeof ui->copy_icon);
  memset(ui->turn_other_parts, 0, sizeof ui->turn_other_parts);
  ui->open_url[0] = '\0';
  ui->copy_text[0] = '\0';
  ui->last_sound = DP_UI_SND_SELECT;
}

void dp_catalog_ui_open_page(dp_catalog_ui *ui, const dp_catalog *cat, int game, int make) {
  if (!ui || !cat) return;
  if ((make ? 1 : 0) != ui->tab_idx) {
    switch_carousel_tab(ui, cat, make, 0);
    ui->tab_anim_offset = 0.0f;
    ui->tab_from = ui->tab_idx;
  }
  ui->last_sound = -1;
  if (game < 0 || (uint32_t)game >= cat->count) return;
  /* an early Dreamport has an address too, and its page shows at it as it does to who has them shown */
  snprintf(ui->open_id, sizeof ui->open_id, "%s", cat->games[game].game_id);
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = collect_systems(ui, cat, systems);
  for (int i = 0; i < sys_count; i++) {
    if (!ci_eq_s(systems[i].id, cat->games[game].console_id)) continue;
    ui->in_system_view = 1;
    ui->sys_sel = i;
    ui->filter_idx = i + 1;
    snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", systems[i].id);
  }
  ui->selected = game;
  clamp_state(ui, cat);
  if (ui->selected != game) return;
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  int vpos = 0;
  (void)count_visible_games(ui, cat, ui->selected, &vpos);
  ui->cam_x = (float)(vpos < 0 ? 0 : vpos) * (float)lay.card_step;
  open_inspect(ui, cat);
  ui->last_sound = -1;
}

static int catalog_request_quit(dp_catalog_ui *ui) {
  if (ui->interactive_quit_confirm) {
    ui->quit_confirm_open = 1;
    ui->quit_confirm_focus = 0;
    ui->last_sound = DP_UI_SND_OPEN;
    return DP_CATALOG_ACT_NONE;
  }
  ui->last_sound = DP_UI_SND_CLOSE;
  return DP_CATALOG_ACT_QUIT;
}

static int catalog_ui_step_input_body(
  dp_catalog_ui *ui,
  dp_catalog *cat,
  dp_profile *profile,
  const catalog_layout *layp,
  const console_entry *systems,
  int sys_count,
  int at_sys,
  const int *vis,
  int vis_count,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_game_index
);

static int catalog_ui_step_input_impl(
  dp_catalog_ui *ui,
  dp_catalog *cat,
  dp_profile *profile,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_game_index
) {
  if (!ui) return DP_CATALOG_ACT_NONE;
  if (out_game_index) *out_game_index = -1;
  ui->last_sound = -1;
  if (mouse_x >= 0 && mouse_y >= 0 &&
      (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y || mouse_clicked)) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
    ui->prev_mouse_x = mouse_x;
    ui->prev_mouse_y = mouse_y;
    ui->hover_anim_ms = 200u;
  }

  /* the ring round what a key lands on shows once a key is pressed, until the mouse is clicked (.keyed);
     clear hover when navigating by keyboard/controller so stationary pointers never leave ghost highlights */
  if (ui_keys) {
    ui->keyed = 1;
    ui->hover_x = -1;
    ui->hover_y = -1;
  }
  if (mouse_clicked) ui->keyed = 0;

  clamp_state(ui, cat);
  catalog_layout lay;
  compute_layout(ui, cat, &lay);

  /* Interactive top-level "Exit Dreamports?" confirmation modal */
  if (ui->quit_confirm_open) {
    if (ui_keys & DP_UI_BACK) {
      ui->quit_confirm_open = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_DOWN | DP_UI_LEFT | DP_UI_RIGHT)) {
      ui->quit_confirm_focus ^= 1;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      int do_quit = (ui->quit_confirm_focus == 1);
      ui->quit_confirm_open = 0;
      ui->last_sound = DP_UI_SND_CLOSE;
      return do_quit ? DP_CATALOG_ACT_QUIT : DP_CATALOG_ACT_NONE;
    }
    if (mouse_clicked) {
      quit_card_box q;
      compute_quit_card(lay.w, lay.h, &q);
      if (point_in_box(mouse_x, mouse_y, q.b0_x, q.b0_y, q.b0_w, q.b0_h)) {
        ui->quit_confirm_open = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_CATALOG_ACT_NONE;
      }
      if (point_in_box(mouse_x, mouse_y, q.b1_x, q.b1_y, q.b1_w, q.b1_h)) {
        ui->quit_confirm_open = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_CATALOG_ACT_QUIT;
      }
      if (!point_in_box(mouse_x, mouse_y, q.cx, q.cy, q.cw, q.ch)) {
        ui->quit_confirm_open = 0;
        ui->last_sound = DP_UI_SND_CLOSE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    return DP_CATALOG_ACT_NONE;
  }

  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);
  int act = catalog_ui_step_input_body(
    ui, cat, profile, &lay, systems, sys_count, at_sys,
    vl.data, vis_count, ui_keys, mouse_x, mouse_y, mouse_clicked, out_game_index
  );
  vis_list_free(&vl);
  return act;
}

static int ins_stop_is_left(int kind) {
  return kind == STOP_OWN || kind == STOP_PLAY || kind == STOP_MK_PLAY;
}

static void ins_remember_col_stop(dp_catalog_ui *ui, const ins_stop *stops, int nstops, int idx) {
  if (!ui || !stops || idx < 0 || idx >= nstops) return;
  if (ins_stop_is_left(stops[idx].kind)) ui->ins_last_left_stop = idx;
  else ui->ins_last_right_stop = idx;
}

static int ins_pick_left_stop(
  const dp_catalog_ui *ui,
  const dp_catalog_game *g,
  const ins_stop *stops,
  int nstops,
  int first_left
) {
  if (first_left < 0) return -1;
  if (ui->ins_last_left_stop >= 0 && ui->ins_last_left_stop < nstops &&
      ins_stop_is_left(stops[ui->ins_last_left_stop].kind)) {
    return ui->ins_last_left_stop;
  }
  if (!ui->ins_is_make && g && g->copies_ready) {
    for (int i = 0; i < nstops; i++) {
      if (stops[i].kind == STOP_PLAY) return i;
    }
  }
  return first_left;
}

static int ins_pick_right_stop(
  const dp_catalog_ui *ui,
  const ins_stop *stops,
  int nstops,
  int first_right
) {
  if (first_right < 0) return -1;
  if (ui->ins_last_right_stop >= 0 && ui->ins_last_right_stop < nstops &&
      !ins_stop_is_left(stops[ui->ins_last_right_stop].kind)) {
    return ui->ins_last_right_stop;
  }
  return first_right;
}

static int catalog_ui_step_input_body(
  dp_catalog_ui *ui,
  dp_catalog *cat,
  dp_profile *profile,
  const catalog_layout *layp,
  const console_entry *systems,
  int sys_count,
  int at_sys,
  const int *vis,
  int vis_count,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_game_index
) {
  catalog_layout lay = *layp;

  if (ui->pane == DP_CATALOG_VIEW_ROW) {
    if (mouse_clicked && ui->search_active) {
      if (lay.osk_btn_w > 0 &&
          point_in_box(mouse_x, mouse_y, lay.osk_btn_x, lay.osk_btn_y, lay.osk_btn_w, lay.osk_btn_h)) {
        ui->osk_manual_toggle = ui->osk_manual_toggle ? 0 : 1;
        ui->search_in_results = 0;
        sync_osk_state(ui);
        ui->last_sound = DP_UI_SND_TICK;
        return DP_CATALOG_ACT_NONE;
      }
      if (point_in_box(mouse_x, mouse_y, lay.search_end_x, lay.search_end_y, lay.search_end_w, lay.search_end_h)) {
        close_search_view(ui, cat);
        ui->last_sound = DP_UI_SND_CLOSE;
        return DP_CATALOG_ACT_NONE;
      }
      if (point_in_box(mouse_x, mouse_y, lay.search_x, lay.search_y, lay.search_w, lay.search_h)) {
        ui->search_in_results = 0;
        sync_osk_state(ui);
        return DP_CATALOG_ACT_NONE;
      }
    }

    /* Docked Controller OSK consumes all keyboard/pad input and OSK-box clicks while open */
    if (ui->search_active && ui->osk.open) {
      int osk_bot = lay.h - lay.bot_h - 6;
      if (mouse_clicked && !dp_osk_ui_contains_point(&ui->osk, lay.w, lay.h, osk_bot, mouse_x, mouse_y)) {
        ui->osk_manual_toggle = 0;
        dp_osk_ui_set_open(&ui->osk, 0, ui->motion);
        /* Let click outside OSK fall through to cards or corners */
      } else {
        char osk_ch[8] = {0};
        dp_osk_result ores = dp_osk_ui_step_input(
          &ui->osk, lay.w, lay.h, osk_bot, ui_keys, mouse_x, mouse_y, mouse_clicked, osk_ch
        );
        if (ores == DP_OSK_RES_CHAR) {
          catalog_handle_text_internal(ui, cat, osk_ch, 0, 1);
        } else if (ores == DP_OSK_RES_BACKSPACE) {
          catalog_handle_text_internal(ui, cat, NULL, 1, ui->osk_had_input);
        } else if (ores == DP_OSK_RES_CLEAR) {
          ui->search_query[0] = '\0';
          ui->osk_had_input = 0;
          ui->grid_scroll = 0;
          ui->grid_scroll_vis = 0.0;
          clamp_state(ui, cat);
        } else if (ores == DP_OSK_RES_DONE) {
          int cur_vis = count_visible_games(ui, cat, -1, NULL);
          if (ui->search_query[0] && cur_vis > 0) {
            ui->search_in_results = 1;
            ui->osk_manual_toggle = 0;
            sync_osk_state(ui);
          } else {
            ui->last_sound = DP_UI_SND_EMPTY;
            if (ui->motion != DP_MOTION_CALM) ui->shake_ms = 1u;
          }
        } else if (ores == DP_OSK_RES_CANCEL) {
          if (ui->search_query[0] && ui->osk_had_input) {
            ui->search_query[0] = '\0';
            ui->osk_had_input = 0;
            ui->grid_scroll = 0;
            ui->grid_scroll_vis = 0.0;
            clamp_state(ui, cat);
          } else {
            close_search_view(ui, cat);
            ui->last_sound = DP_UI_SND_BACK;
          }
        }
        if (ui->last_sound < 0 && ui->osk.last_sound >= 0) ui->last_sound = ui->osk.last_sound;
        if (ui_keys != 0u || mouse_clicked) return DP_CATALOG_ACT_NONE;
      }
    }

    if (ui->search_active && (ui_keys & DP_UI_BACK)) {
      close_search_view(ui, cat);
      ui->last_sound = DP_UI_SND_BACK;
      return DP_CATALOG_ACT_NONE;
    }

    /* While search input is focused (keyboard, controller, or touch), Down/Activate enters results only when
       results exist; all other keys/buttons stay trapped cleanly so nothing leaks into the dimmed carousel. */
    if (ui->search_active && !ui->search_in_results && !mouse_clicked) {
      if (ui_keys & (DP_UI_ACTIVATE | DP_UI_DOWN)) {
        if (ui->search_query[0] && vis_count > 0) {
          ui->search_in_results = 1;
          sync_osk_state(ui);
        } else if (ui->search_query[0] && vis_count == 0 && (ui_keys & DP_UI_ACTIVATE)) {
          ui->last_sound = DP_UI_SND_EMPTY;
          if (ui->motion != DP_MOTION_CALM) ui->shake_ms = 1u;
        }
        return DP_CATALOG_ACT_NONE;
      }
      if (ui_keys != 0u) return DP_CATALOG_ACT_NONE;
    }

    if (ui->search_active && ui->search_in_results && !mouse_clicked && (ui_keys & DP_UI_UP)) {
      int return_to_box = 1;
      if (is_grid_active(ui, at_sys) && vis_count > 0) {
        grid_layout gl;
        compute_grid_layout(ui, &lay, vis_count, &gl);
        int vp = find_visible_pos(vis, vis_count, ui->selected);
        if (vp >= gl.cols) return_to_box = 0;
      }
      if (return_to_box) {
        ui->search_in_results = 0;
        sync_osk_state(ui);
        return DP_CATALOG_ACT_NONE;
      }
    }

    if (ui_keys & DP_UI_SEARCH) {
      if (!ui->search_active) {
        open_search_view(ui, cat);
        ui->last_sound = DP_UI_SND_OPEN;
      } else if (ui->search_in_results) {
        ui->search_in_results = 0;
        sync_osk_state(ui);
        ui->last_sound = DP_UI_SND_TICK;
      }
      return DP_CATALOG_ACT_NONE;
    }
  }

  /* Global shortcuts & top-bar/corner clicks */
  if (ui_keys & DP_UI_SOUND) {
    ui->last_sound = -1; /* main.c plays DP_UI_SND_ON or DP_UI_SND_OFF around the toggle */
    return DP_CATALOG_ACT_TOGGLE_SOUND;
  }
  if (ui->pane == DP_CATALOG_VIEW_ROW) {
    if (ui_keys & DP_UI_SETTINGS) {
      ui->last_sound = DP_UI_SND_SELECT;
      if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
      return DP_CATALOG_ACT_SETTINGS;
    }
    if (ui_keys & DP_UI_ABOUT) {
      ui->last_sound = DP_UI_SND_OPEN;
      if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
      return DP_CATALOG_ACT_ABOUT;
    }
    if (ui_keys & DP_UI_PROFILE) {
      ui->last_sound = DP_UI_SND_OPEN;
      if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
      return DP_CATALOG_ACT_PROFILE;
    }
  }
  if (ui_keys & DP_UI_GET_GAMES) {
    ui->last_sound = DP_UI_SND_SELECT;
    return DP_CATALOG_ACT_GET_GAMES;
  }
  if (ui_keys & DP_UI_THEME) {
    ui->last_sound = DP_UI_SND_TOGGLE;
    return DP_CATALOG_ACT_THEME;
  }
  if (ui_keys & DP_UI_TROPHIES) {
    if (vis_count > 0) {
      if (out_game_index) *out_game_index = ui->selected;
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_ACHIEVEMENTS;
    }
    return DP_CATALOG_ACT_NONE;
  }
  if (ui_keys & DP_UI_REPORT) {
    if (out_game_index && vis_count > 0) *out_game_index = ui->selected;
    ui->last_sound = DP_UI_SND_SELECT;
    return DP_CATALOG_ACT_REPORT;
  }
  if (ui_keys & DP_UI_VIEWER) {
    if (vis_count > 0) {
      if (out_game_index) *out_game_index = ui->selected;
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_VIEWER;
    }
    return DP_CATALOG_ACT_NONE;
  }

  if (ui->pane == DP_CATALOG_VIEW_ROW && ui->search_active && ui->search_query[0] && !mouse_clicked) {
    if (ui_keys & (DP_UI_PREV_PART | DP_UI_TAB_PREV)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_NEXT_PART | DP_UI_TAB_NEXT)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
      return DP_CATALOG_ACT_NONE;
    }
    if (vis_count > 0 && ui->tab_idx == 0 && (ui_keys & DP_CATALOG_UI_FAVORITE_BIT)) {
      return toggle_favorite_game(ui, cat, ui->selected, out_game_index);
    }
    if (vis_count > 0 && (ui_keys & DP_UI_PLAY)) {
      const dp_catalog_game *sg = &cat->games[ui->selected];
      if (out_game_index) *out_game_index = ui->selected;
      if (ui->tab_idx == 1 && !(sg->module_path[0] || sg->ported > 0)) {
        ui->last_sound = DP_UI_SND_EMPTY;
        return DP_CATALOG_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_SELECT;
      return sg->copies_ready ? DP_CATALOG_ACT_PLAY : DP_CATALOG_ACT_SETUP_TO_PLAY;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      if (vis_count > 0) {
        open_inspect(ui, cat);
        if (out_game_index) *out_game_index = ui->selected;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (vis_count > 0) {
      int vpos = find_visible_pos(vis, vis_count, ui->selected);
      if (is_grid_active(ui, at_sys)) {
        grid_layout gl;
        compute_grid_layout(ui, &lay, vis_count, &gl);
        int cols = gl.cols > 0 ? gl.cols : 1;
        int next = vpos;
        if (ui_keys & DP_UI_HOME) next = 0;
        else if (ui_keys & DP_UI_END) next = vis_count - 1;
        else if (ui_keys & DP_UI_LEFT) next = (vpos > 0) ? (vpos - 1) : -1;
        else if (ui_keys & DP_UI_RIGHT) next = (vpos + 1 < vis_count) ? (vpos + 1) : -1;
        else if (ui_keys & DP_UI_UP) next = (vpos >= cols) ? (vpos - cols) : -1;
        else if (ui_keys & DP_UI_DOWN) {
          if (vpos + cols < vis_count) next = vpos + cols;
          else if ((vpos / cols) < ((vis_count - 1) / cols)) next = vis_count - 1;
          else next = -1;
        }
        if (next < 0) {
          ui->last_sound = DP_UI_SND_EDGE;
        } else if (next != vpos) {
          ui->selected = vis[next];
          grid_ensure_visible(ui, &lay, vis_count, next);
          ui->last_sound = DP_UI_SND_MOVE;
        }
      } else {
        if (ui_keys & DP_UI_HOME) {
          if (vpos != 0) {
            ui->selected = vis[0];
            ui->last_sound = DP_UI_SND_MOVE;
          }
        } else if (ui_keys & DP_UI_END) {
          if (vpos != vis_count - 1) {
            ui->selected = vis[vis_count - 1];
            ui->last_sound = DP_UI_SND_MOVE;
          }
        } else {
          int dir = (ui_keys & DP_UI_LEFT) ? -1 : ((ui_keys & DP_UI_RIGHT) ? 1 : 0);
          if (dir && (vpos + dir < 0 || vpos + dir >= vis_count)) {
            bump_row(ui, dir);
          } else if (dir) {
            vpos += dir;
            ui->selected = vis[vpos];
            ui->last_sound = DP_UI_SND_MOVE;
          }
        }
      }
      if (out_game_index) *out_game_index = ui->selected;
    }
    return DP_CATALOG_ACT_NONE;
  }

  if (mouse_clicked) {
    /* a game's page keeps the top bar's sound only when it is wide, and its parts never */
    int top_shown = ui->pane != DP_CATALOG_VIEW_INSPECT || (lay.w > DP_TOK_BP_PHONE_W && lay.h > 500);
    if (top_shown &&
        point_in_box(mouse_x, mouse_y, lay.btn_sound_x, lay.btn_sound_y, lay.btn_sound_w, lay.btn_sound_h)) {
      ui->last_sound = -1; /* main.c plays DP_UI_SND_ON or DP_UI_SND_OFF around the toggle */
      return DP_CATALOG_ACT_TOGGLE_SOUND;
    }
    if (!ui->search_active && ui->pane == DP_CATALOG_VIEW_ROW) {
      if (lay.shoulders && point_in_box(mouse_x, mouse_y, lay.btn_l_x, lay.btn_l_y, lay.btn_l_w, lay.btn_l_h)) {
        switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
        return DP_CATALOG_ACT_NONE;
      }
      if (lay.shoulders && point_in_box(mouse_x, mouse_y, lay.btn_r_x, lay.btn_r_y, lay.btn_r_w, lay.btn_r_h)) {
        switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
        return DP_CATALOG_ACT_NONE;
      }
      if (point_in_box(mouse_x, mouse_y, lay.tab0_x, lay.tab0_y, lay.tab0_w, lay.tab0_h)) {
        switch_carousel_tab(ui, cat, 0, 0);
        return DP_CATALOG_ACT_NONE;
      }
      if (point_in_box(mouse_x, mouse_y, lay.tab1_x, lay.tab1_y, lay.tab1_w, lay.tab1_h)) {
        switch_carousel_tab(ui, cat, 1, 0);
        return DP_CATALOG_ACT_NONE;
      }
      /* Dreamports Shelf/View Strip (40px touch hit band around 34px visual strip) */
      if (lay.shelf_show && mouse_y >= lay.shelf_y - 3 && mouse_y < lay.shelf_y + lay.shelf_h + 3) {
        int sx = lay.shelf_seg_x + DP_TOK_FRAME_PX;
        for (int i = 0; i < lay.shelf_seg_count; i++) {
          int sw = lay.shelf_seg_widths[i];
          if (mouse_x >= sx && mouse_x < sx + sw) {
            ui->shelf_focused = 0;
            activate_shelf_stop(ui, cat, &lay, i);
            return DP_CATALOG_ACT_NONE;
          }
          sx += sw;
        }
        if (lay.shelf_has_right) {
          if (point_in_box(mouse_x, mouse_y, lay.btn_sort_x, lay.shelf_y - 3, lay.btn_sort_w, lay.shelf_h + 6)) {
            ui->shelf_focused = 0;
            activate_shelf_stop(ui, cat, &lay, lay.shelf_seg_count);
            return DP_CATALOG_ACT_NONE;
          }
          if (point_in_box(mouse_x, mouse_y, lay.btn_view_x, lay.shelf_y - 3, lay.btn_view_w, lay.shelf_h + 6)) {
            int want_grid = (mouse_x >= lay.btn_view_x + lay.btn_view_w / 2) ? 1 : 0;
            ui->shelf_focused = 0;
            if (want_grid != ui->grid_mode) {
              activate_shelf_stop(ui, cat, &lay, lay.shelf_seg_count + 1);
            } else {
              ui->last_sound = DP_UI_SND_TICK;
            }
            return DP_CATALOG_ACT_NONE;
          }
        }
      }
    }

    /* a phone held sideways keeps Back at the foot of a rail of its own */
    int back_y = (ui->pane == DP_CATALOG_VIEW_INSPECT && lay.w > DP_TOK_BP_PHONE_W && lay.h <= 500)
      ? lay.h - 10 - lay.corner_h
      : lay.corner_y;
    if (lay.show_back && point_in_box(mouse_x, mouse_y, lay.btn_back_x, back_y, lay.btn_back_w, lay.corner_h)) {
      if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
        ui->pane = DP_CATALOG_VIEW_ROW;
        dp_catalog_ui_set_note(ui, "", 0);
        sync_osk_state(ui);
      } else {
        ui->in_system_view = 0;
        ui->filter_console[0] = '\0';
        ui->filter_idx = 0;
        ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
      }
      ui->last_sound = DP_UI_SND_BACK;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui->pane == DP_CATALOG_VIEW_ROW) {
      int shift = corner_inside_shift(ui, &lay);
      if (point_in_box(mouse_x, mouse_y, lay.btn_set_x + shift, lay.corner_y, lay.btn_set_w, lay.corner_h)) {
        if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
        ui->last_sound = DP_UI_SND_SELECT;
        return DP_CATALOG_ACT_SETTINGS;
      }
      if (point_in_box(mouse_x, mouse_y, lay.btn_about_x + shift, lay.corner_y, lay.btn_about_w, lay.corner_h)) {
        if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_ABOUT;
      }
      if (lay.btn_get_w > 0 &&
          point_in_box(mouse_x, mouse_y, lay.btn_get_x, lay.corner_y, lay.btn_get_w, lay.corner_h)) {
        ui->last_sound = DP_UI_SND_SELECT;
        return DP_CATALOG_ACT_GET_GAMES;
      }
      if (point_in_box(mouse_x, mouse_y, lay.btn_prof_x, lay.corner_y, lay.btn_prof_w, lay.corner_h)) {
        if (vis_count > 0 && out_game_index) *out_game_index = ui->selected;
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_PROFILE;
      }
      if (!ui->search_active && lay.btn_find_w > 0 &&
          point_in_box(mouse_x, mouse_y, lay.btn_find_x, lay.corner_y, lay.btn_find_w, lay.corner_h)) {
        open_search_view(ui, cat);
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_NONE;
      }
    }
  }

  /* Keyboard / controller focus inside the Shelf/View Strip */
  if (ui->pane == DP_CATALOG_VIEW_ROW && ui->shelf_focused && lay.shelf_show && !mouse_clicked) {
    if (ui->shelf_focus_idx < 0) ui->shelf_focus_idx = 0;
    if (ui->shelf_focus_idx >= lay.shelf_total_stops) ui->shelf_focus_idx = lay.shelf_total_stops - 1;
    if (ui_keys & (DP_UI_PREV_PART | DP_UI_TAB_PREV)) {
      ui->shelf_focused = 0;
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_NEXT_PART | DP_UI_TAB_NEXT)) {
      ui->shelf_focused = 0;
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      if (lay.shelf_has_right) {
        activate_shelf_stop(ui, cat, &lay, lay.shelf_seg_count + 1);
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      if (ui->shelf_focus_idx > 0) {
        ui->shelf_focus_idx--;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->shelf_focus_idx + 1 < lay.shelf_total_stops) {
        ui->shelf_focus_idx++;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_HOME) {
      ui->shelf_focus_idx = 0;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_END) {
      ui->shelf_focus_idx = lay.shelf_total_stops - 1;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      activate_shelf_stop(ui, cat, &lay, ui->shelf_focus_idx);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_DOWN) {
      ui->shelf_focused = 0;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_BACK) {
      ui->shelf_focused = 0;
      ui->last_sound = DP_UI_SND_BACK;
      return DP_CATALOG_ACT_NONE;
    }
    return DP_CATALOG_ACT_NONE;
  }
  if (!lay.shelf_show) ui->shelf_focused = 0;

  /* Two-level Systems row interaction */
  if (at_sys) {
    if (ui_keys & (DP_UI_PREV_PART | DP_UI_TAB_PREV)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_NEXT_PART | DP_UI_TAB_NEXT)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      cycle_tab_or_console(ui, cat);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_BACK) {
      return catalog_request_quit(ui);
    }
    if (ui_keys & DP_UI_HOME) {
      if (ui->sys_sel != 0) {
        ui->sys_sel = 0;
        if (systems[0].first_game_idx >= 0) ui->selected = systems[0].first_game_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_END) {
      if (ui->sys_sel != sys_count - 1) {
        ui->sys_sel = sys_count - 1;
        if (systems[ui->sys_sel].first_game_idx >= 0) ui->selected = systems[ui->sys_sel].first_game_idx;
        ui->last_sound = DP_UI_SND_MOVE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui->tab_idx == 0 && lay.shelf_show && (ui_keys & DP_UI_UP)) {
      focus_shelf_strip(ui, &lay);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_LEFT | DP_UI_UP | DP_UI_RIGHT | DP_UI_DOWN)) {
      /* the row stops at its ends, and bumps there, as the site's does */
      int dir = (ui_keys & (DP_UI_LEFT | DP_UI_UP)) ? -1 : 1;
      if (ui->sys_sel + dir < 0 || ui->sys_sel + dir >= sys_count) {
        bump_row(ui, dir);
        return DP_CATALOG_ACT_NONE;
      }
      ui->sys_sel += dir;
      if (systems[ui->sys_sel].first_game_idx >= 0) ui->selected = systems[ui->sys_sel].first_game_idx;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      if (strcmp(systems[ui->sys_sel].id, "_start") == 0) {
        snprintf(ui->open_url, sizeof ui->open_url, "%s", DP_MAKE_GUIDE_URL);
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_OPEN_URL;
      }
      ui->in_system_view = 1;
      snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", systems[ui->sys_sel].id);
      ui->selected = systems[ui->sys_sel].first_game_idx;
      ui->cam_x = 0.0f;
      clamp_state(ui, cat);
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_NONE;
    }
    if (mouse_clicked) {
      if (point_in_box(mouse_x, mouse_y, lay.np_x, lay.np_y, lay.np_w, lay.np_h)) {
        if (strcmp(systems[ui->sys_sel].id, "_start") == 0) {
          snprintf(ui->open_url, sizeof ui->open_url, "%s", DP_MAKE_GUIDE_URL);
          ui->last_sound = DP_UI_SND_OPEN;
          return DP_CATALOG_ACT_OPEN_URL;
        }
        ui->in_system_view = 1;
        snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", systems[ui->sys_sel].id);
        ui->selected = systems[ui->sys_sel].first_game_idx;
        ui->cam_x = 0.0f;
        clamp_state(ui, cat);
        ui->last_sound = DP_UI_SND_SELECT;
        return DP_CATALOG_ACT_NONE;
      }
      for (int si = 0; si < sys_count; si++) {
        slot_box box;
        slot_place(&lay, si, ui->cam_x, &box);
        if (point_in_box(mouse_x, mouse_y, box.x, box.y, box.w, box.h)) {
          if (si == ui->sys_sel) {
            if (strcmp(systems[si].id, "_start") == 0) {
              snprintf(ui->open_url, sizeof ui->open_url, "%s", DP_MAKE_GUIDE_URL);
              ui->last_sound = DP_UI_SND_OPEN;
              return DP_CATALOG_ACT_OPEN_URL;
            }
            ui->in_system_view = 1;
            snprintf(ui->filter_console, sizeof ui->filter_console, "%.23s", systems[si].id);
            ui->selected = systems[si].first_game_idx;
            ui->cam_x = 0.0f;
            clamp_state(ui, cat);
            ui->last_sound = DP_UI_SND_SELECT;
          } else {
            ui->sys_sel = si;
            if (systems[si].first_game_idx >= 0) ui->selected = systems[si].first_game_idx;
            ui->last_sound = DP_UI_SND_MOVE;
          }
          return DP_CATALOG_ACT_NONE;
        }
      }
    }
    return DP_CATALOG_ACT_NONE;
  }

  if (vis_count == 0) {
    if (mouse_clicked &&
        (point_in_box(mouse_x, mouse_y, lay.center_x, lay.row_y - lay.rise - lay.card_h / 2, lay.card_w, lay.card_h) ||
         point_in_box(mouse_x, mouse_y, lay.np_x, lay.np_y, lay.np_w, lay.np_h))) {
      if (!cat || cat->count == 0u) {
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_GET_GAMES;
      }
      ui->last_sound = DP_UI_SND_EMPTY;
      if (ui->motion != DP_MOTION_CALM) ui->shake_ms = 1u;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_PREV_PART | DP_UI_TAB_PREV)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_NEXT_PART | DP_UI_TAB_NEXT)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui->tab_idx == 0 && lay.shelf_show && (ui_keys & DP_UI_UP)) {
      focus_shelf_strip(ui, &lay);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      if (!cat || cat->count == 0u) {
        ui->last_sound = DP_UI_SND_OPEN;
        return DP_CATALOG_ACT_GET_GAMES;
      }
      ui->last_sound = DP_UI_SND_EMPTY;
      if (ui->motion != DP_MOTION_CALM) ui->shake_ms = 1u;
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_BACK) {
      if (ui->in_system_view) {
        ui->in_system_view = 0;
        ui->filter_console[0] = '\0';
        ui->filter_idx = 0;
        ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
        ui->last_sound = DP_UI_SND_BACK;
        return DP_CATALOG_ACT_NONE;
      }
      return catalog_request_quit(ui);
    }
    return DP_CATALOG_ACT_NONE;
  }

  int vpos = find_visible_pos(vis, vis_count, ui->selected);
  dp_catalog_game *g = &cat->games[ui->selected];
  if (out_game_index) *out_game_index = ui->selected;

  if (ui->pane == DP_CATALOG_VIEW_ROW) {
    if (ui_keys & (DP_UI_PREV_PART | DP_UI_TAB_PREV)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, -1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & (DP_UI_NEXT_PART | DP_UI_TAB_NEXT)) {
      switch_carousel_tab(ui, cat, (ui->tab_idx + 1) % 2, 1);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui->tab_idx == 0 && (ui_keys & DP_CATALOG_UI_FAVORITE_BIT)) {
      return toggle_favorite_game(ui, cat, ui->selected, out_game_index);
    }
    if (ui_keys & DP_UI_NEXT_PANE) {
      if (ui->tab_idx == 0 && !ui->search_active) {
        ui->grid_mode = ui->grid_mode ? 0 : 1;
        ui->grid_scroll = 0;
        ui->grid_scroll_vis = 0.0;
        if (ui->grid_mode) grid_ensure_visible(ui, &lay, vis_count, vpos);
        ui->last_sound = DP_UI_SND_TOGGLE;
      } else {
        cycle_tab_or_console(ui, cat);
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_HOME) {
      if (vpos != 0) {
        ui->selected = vis[0];
        ui->detail_item = 0;
        ui->extra_sel = 0;
        ui->ins_scroll = 0;
        dp_catalog_ui_set_note(ui, "", 0);
        if (is_grid_active(ui, at_sys)) grid_ensure_visible(ui, &lay, vis_count, 0);
        ui->last_sound = DP_UI_SND_MOVE;
      }
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_END) {
      if (vpos != vis_count - 1) {
        ui->selected = vis[vis_count - 1];
        ui->detail_item = 0;
        ui->extra_sel = 0;
        ui->ins_scroll = 0;
        dp_catalog_ui_set_note(ui, "", 0);
        if (is_grid_active(ui, at_sys)) grid_ensure_visible(ui, &lay, vis_count, vis_count - 1);
        ui->last_sound = DP_UI_SND_MOVE;
      }
      return DP_CATALOG_ACT_NONE;
    }

    if (is_grid_active(ui, at_sys)) {
      grid_layout gl;
      compute_grid_layout(ui, &lay, vis_count, &gl);
      int cols = gl.cols > 0 ? gl.cols : 1;
      if (mouse_clicked && mouse_y >= gl.band_y0 && mouse_y < gl.band_y1) {
        int my_rel = mouse_y - gl.band_y0;
        for (int vi = 0; vi < vis_count; vi++) {
          int cx, cy, cw, ch;
          grid_card_rect(&gl, vi, &cx, &cy, &cw, &ch);
          if (point_in_box(mouse_x, my_rel, cx, cy, cw, ch)) {
            if (ui->search_active && ui->search_query[0]) ui->search_in_results = 1;
            ui->selected = vis[vi];
            g = &cat->games[ui->selected];
            if (out_game_index) *out_game_index = ui->selected;
            ui->detail_item = 0;
            ui->extra_sel = 0;
            ui->ins_scroll = 0;
            dp_catalog_ui_set_note(ui, "", 0);
            if (is_continue_direct_launch(ui, g)) {
              ui->last_sound = DP_UI_SND_SELECT;
              return DP_CATALOG_ACT_PLAY;
            }
            open_inspect(ui, cat);
            return DP_CATALOG_ACT_NONE;
          }
        }
      }
      if (ui_keys & DP_UI_BACK) {
        if (ui->in_system_view && sys_count >= 1) {
          ui->in_system_view = 0;
          ui->filter_console[0] = '\0';
          ui->filter_idx = 0;
          ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
          ui->last_sound = DP_UI_SND_BACK;
          return DP_CATALOG_ACT_NONE;
        }
        return catalog_request_quit(ui);
      }
      if (ui_keys & (DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT)) {
        int page_rows = gl.band_h / (gl.card_h + gl.gutter);
        if (page_rows < 1) page_rows = 1;
        int next = vpos + ((ui_keys & DP_UI_PAGE_PREV) ? -(page_rows * cols) : (page_rows * cols));
        if (next < 0) next = 0;
        if (next >= vis_count) next = vis_count - 1;
        if (next != vpos) {
          ui->selected = vis[next];
          ui->detail_item = 0;
          ui->extra_sel = 0;
          ui->ins_scroll = 0;
          dp_catalog_ui_set_note(ui, "", 0);
          grid_ensure_visible(ui, &lay, vis_count, next);
          ui->last_sound = DP_UI_SND_MOVE;
        } else {
          ui->last_sound = DP_UI_SND_EDGE;
        }
        return DP_CATALOG_ACT_NONE;
      }
      if (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT | DP_UI_UP | DP_UI_DOWN)) {
        if ((ui_keys & DP_UI_UP) && vpos < cols) {
          if (lay.shelf_show) {
            focus_shelf_strip(ui, &lay);
          } else {
            ui->last_sound = DP_UI_SND_EDGE;
          }
          return DP_CATALOG_ACT_NONE;
        }
        int next = -1;
        if (ui_keys & DP_UI_LEFT) {
          if (vpos > 0) next = vpos - 1;
        } else if (ui_keys & DP_UI_RIGHT) {
          if (vpos + 1 < vis_count) next = vpos + 1;
        } else if (ui_keys & DP_UI_UP) {
          next = vpos - cols;
        } else if (ui_keys & DP_UI_DOWN) {
          if (vpos + cols < vis_count) next = vpos + cols;
          else if ((vpos / cols) < ((vis_count - 1) / cols)) next = vis_count - 1;
        }
        if (next < 0 || next >= vis_count || next == vpos) {
          ui->last_sound = DP_UI_SND_EDGE;
        } else {
          ui->selected = vis[next];
          ui->detail_item = 0;
          ui->extra_sel = 0;
          ui->ins_scroll = 0;
          dp_catalog_ui_set_note(ui, "", 0);
          grid_ensure_visible(ui, &lay, vis_count, next);
          ui->last_sound = DP_UI_SND_MOVE;
        }
        return DP_CATALOG_ACT_NONE;
      }
    } else {
      if (mouse_clicked) {
        if (point_in_box(mouse_x, mouse_y, lay.np_x, lay.np_y, lay.np_w, lay.np_h)) {
          if (is_continue_direct_launch(ui, g)) {
            ui->last_sound = DP_UI_SND_SELECT;
            return DP_CATALOG_ACT_PLAY;
          }
          open_inspect(ui, cat);
          return DP_CATALOG_ACT_NONE;
        }
        for (int vi = 0; vi < vis_count; vi++) {
          slot_box box;
          slot_place(&lay, vi, ui->cam_x, &box);
          if (point_in_box(mouse_x, mouse_y, box.x, box.y, box.w, box.h)) {
            if (vi == vpos) {
              if (ui->search_active && ui->search_query[0]) ui->search_in_results = 1;
              if (is_continue_direct_launch(ui, g)) {
                ui->last_sound = DP_UI_SND_SELECT;
                return DP_CATALOG_ACT_PLAY;
              }
              open_inspect(ui, cat);
            } else {
              if (ui->search_active && ui->search_query[0]) ui->search_in_results = 1;
              ui->selected = vis[vi];
              ui->detail_item = 0;
              ui->extra_sel = 0;
              ui->ins_scroll = 0;
              dp_catalog_ui_set_note(ui, "", 0);
              ui->last_sound = DP_UI_SND_MOVE;
            }
            return DP_CATALOG_ACT_NONE;
          }
        }
      }

      if (ui_keys & DP_UI_BACK) {
        if (ui->in_system_view && sys_count >= 1) {
          ui->in_system_view = 0;
          ui->filter_console[0] = '\0';
          ui->filter_idx = 0;
          ui->cam_x = (float)ui->sys_sel * (float)lay.card_step;
          ui->last_sound = DP_UI_SND_BACK;
          return DP_CATALOG_ACT_NONE;
        }
        return catalog_request_quit(ui);
      }
      if (ui->tab_idx == 0 && lay.shelf_show && (ui_keys & DP_UI_UP)) {
        focus_shelf_strip(ui, &lay);
        return DP_CATALOG_ACT_NONE;
      }
      if (ui_keys & (DP_UI_LEFT | DP_UI_UP | DP_UI_RIGHT | DP_UI_DOWN)) {
        /* the row stops at its ends, and bumps there, as the site's does */
        int dir = (ui_keys & (DP_UI_LEFT | DP_UI_UP)) ? -1 : 1;
        if (vpos + dir < 0 || vpos + dir >= vis_count) {
          bump_row(ui, dir);
          return DP_CATALOG_ACT_NONE;
        }
        vpos += dir;
        ui->selected = vis[vpos];
        ui->detail_item = 0;
        ui->extra_sel = 0;
        ui->ins_scroll = 0;
        dp_catalog_ui_set_note(ui, "", 0);
        ui->last_sound = DP_UI_SND_MOVE;
        return DP_CATALOG_ACT_NONE;
      }
    }

    if (ui_keys & DP_UI_ACTIVATE) {
      if (is_continue_direct_launch(ui, g)) {
        ui->last_sound = DP_UI_SND_SELECT;
        return DP_CATALOG_ACT_PLAY;
      }
      open_inspect(ui, cat);
      return DP_CATALOG_ACT_NONE;
    }
    if (ui_keys & DP_UI_SECONDARY) {
      if (ui->tab_idx == 0 && !ui->search_active && ui->shelf == DP_CATALOG_SHELF_CONTINUE) {
        open_inspect(ui, cat);
        return DP_CATALOG_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_SELECT;
      return DP_CATALOG_ACT_COPIES;
    }
    if (ui_keys & DP_UI_PLAY) {
      if (ui->tab_idx == 1 && !(g->module_path[0] || g->ported > 0)) {
        ui->last_sound = DP_UI_SND_EMPTY;
        return DP_CATALOG_ACT_NONE;
      }
      ui->last_sound = DP_UI_SND_SELECT;
      return g->copies_ready ? DP_CATALOG_ACT_PLAY : DP_CATALOG_ACT_SETUP_TO_PLAY;
    }
    return DP_CATALOG_ACT_NONE;
  }

  /* A game's page (InspectCard.astro): what a press lands on, in the site's page's order */
  ins_layout L;
  ins_compute(ui, g, &lay, &L);
  ins_stop stops[INS_MAX_STOPS];
  int nstops = ins_stops(ui, g, stops);
  if (ui->detail_item >= nstops) ui->detail_item = nstops - 1;

  if (mouse_clicked) {
    if (L.has_fav_btn) {
      double top, bottom;
      ins_room(&L, STOP_EXTRA, &top, &bottom);
      double fy = L.fav_y - L.scroll_vis;
      if ((double)mouse_y >= top && (double)mouse_y < bottom &&
          (double)mouse_x >= L.fav_x - 3.0 && (double)mouse_x < L.fav_x + L.fav_sz + 3.0 &&
          (double)mouse_y >= fy - 3.0 && (double)mouse_y < fy + L.fav_sz + 3.0) {
        return toggle_favorite_game(ui, cat, ui->selected, out_game_index);
      }
    }
    if (ins_hit_switch(&L, ui, g, mouse_x, mouse_y)) {
      toggle_extra_action(ui, g, ui->extra_sel, profile);
      return DP_CATALOG_ACT_NONE;
    }
    int hit = ins_hit(ui, &L, g, stops, nstops, mouse_x, mouse_y);
    if (hit >= 0) {
      ui->detail_item = hit;
      ins_remember_col_stop(ui, stops, nstops, hit);
      if (stops[hit].kind == STOP_EXTRA) {
        if (ui->extra_sel != stops[hit].index && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
        ui->extra_sel = stops[hit].index;
        ui->last_sound = DP_UI_SND_TICK;
        return DP_CATALOG_ACT_NONE;
      }
      return ins_press(ui, &lay, &L, g, stops[hit], profile);
    }
    if (ins_hit_detail_link(&L, ui, g, mouse_x, mouse_y, ui->open_url, sizeof ui->open_url)) {
      ui->last_sound = DP_UI_SND_OPEN;
      return DP_CATALOG_ACT_OPEN_URL;
    }
  }

  if (!ui->ins_is_make && (ui_keys & DP_CATALOG_UI_FAVORITE_BIT)) {
    return toggle_favorite_game(ui, cat, ui->selected, out_game_index);
  }
  if (ui_keys & DP_UI_BACK) {
    ui->pane = DP_CATALOG_VIEW_ROW;
    ui->ins_reveal_scroll = -1;
    dp_catalog_ui_set_note(ui, "", 0);
    sync_osk_state(ui);
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_CATALOG_ACT_NONE;
  }
  if (ui_keys & (DP_UI_PAGE_PREV | DP_UI_PAGE_NEXT)) {
    int page_h = js_round((L.scroll_all ? L.view_h : L.text_h) * 0.85);
    if (page_h < INS_WHEEL_STEP * 2) page_h = INS_WHEEL_STEP * 2;
    int dy = (ui_keys & DP_UI_PAGE_PREV) ? -page_h : page_h;
    int next = L.scroll + dy;
    if (next < 0) next = 0;
    if (next > L.max_scroll) next = L.max_scroll;
    ui->ins_reveal_scroll = -1;
    if (next != L.scroll) {
      ui->ins_scroll = next;
      ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
      if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)next;
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CATALOG_ACT_NONE;
  }
  if (ui_keys & (DP_UI_HOME | DP_UI_END)) {
    if (stops[ui->detail_item].kind == STOP_EXTRA && g->extra_count > 0u) {
      int want_ex = (ui_keys & DP_UI_HOME) ? 0 : ((int)g->extra_count - 1);
      for (int i = 0; i < nstops; i++) {
        if (stops[i].kind == STOP_EXTRA && stops[i].index == want_ex) {
          if (ui->detail_item != i || ui->extra_sel != want_ex) {
            ui->detail_item = i;
            if (ui->extra_sel != want_ex && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
            ui->extra_sel = want_ex;
            ins_show_stop(ui, &L, g, stops[i]);
            ui->last_sound = DP_UI_SND_TICK;
          }
          break;
        }
      }
      return DP_CATALOG_ACT_NONE;
    }
    int next = (ui_keys & DP_UI_HOME) ? 0 : L.max_scroll;
    ui->ins_reveal_scroll = -1;
    if (next != L.scroll) {
      ui->ins_scroll = next;
      ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
      if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)next;
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_CATALOG_ACT_NONE;
  }
  if (L.mode != INS_PHONE) {
    /* Column-aware 2D spatial navigation on 2-column Inspect/Make (INS_WIDE / INS_SIDEWAYS) */
    int first_left = -1, last_left = -1, first_right = -1;
    for (int i = 0; i < nstops; i++) {
      if (ins_stop_is_left(stops[i].kind)) {
        if (first_left < 0) first_left = i;
        last_left = i;
      } else if (first_right < 0) {
        first_right = i;
      }
    }
    ins_stop cur = stops[ui->detail_item];
    int in_left = ins_stop_is_left(cur.kind);
    ins_remember_col_stop(ui, stops, nstops, ui->detail_item);

    if (ui_keys & DP_UI_NEXT_PANE) {
      int target = in_left ? ins_pick_right_stop(ui, stops, nstops, first_right)
                           : ins_pick_left_stop(ui, g, stops, nstops, first_left);
      if (target >= 0 && target != ui->detail_item) {
        ui->detail_item = target;
        ui->ins_reveal_scroll = -1;
        ins_remember_col_stop(ui, stops, nstops, target);
        if (stops[target].kind == STOP_EXTRA) {
          if (ui->extra_sel != stops[target].index && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
          ui->extra_sel = stops[target].index;
          ui->last_sound = DP_UI_SND_TICK;
        } else {
          ui->last_sound = DP_UI_SND_MOVE;
        }
        ins_show_stop(ui, &L, g, stops[target]);
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CATALOG_ACT_NONE;
    }

    if (ui_keys & (DP_UI_LEFT | DP_UI_RIGHT | DP_UI_UP | DP_UI_DOWN)) {
      int target = -1;
      int cols = L.ex_cols > 0 ? L.ex_cols : 1;

      if (ui_keys & DP_UI_LEFT) {
        if (cur.kind == STOP_EXTRA && (cur.index % cols) > 0 && ui->detail_item > 0 &&
            stops[ui->detail_item - 1].kind == STOP_EXTRA) {
          target = ui->detail_item - 1;
        } else if (cur.kind == STOP_LANG && cur.index > 0 && ui->detail_item > 0 &&
                   stops[ui->detail_item - 1].kind == STOP_LANG) {
          target = ui->detail_item - 1;
        } else if (!in_left && first_left >= 0) {
          target = ins_pick_left_stop(ui, g, stops, nstops, first_left);
        }
      } else if (ui_keys & DP_UI_RIGHT) {
        if (in_left && first_right >= 0) {
          target = ins_pick_right_stop(ui, stops, nstops, first_right);
        } else if (cur.kind == STOP_EXTRA && ((cur.index + 1) % cols) != 0 &&
                   ui->detail_item + 1 < nstops && stops[ui->detail_item + 1].kind == STOP_EXTRA) {
          target = ui->detail_item + 1;
        } else if (cur.kind == STOP_LANG && ui->detail_item + 1 < nstops &&
                   stops[ui->detail_item + 1].kind == STOP_LANG) {
          target = ui->detail_item + 1;
        }
      } else {
        int dir = (ui_keys & DP_UI_UP) ? -1 : 1;
        if (in_left) {
          int cand = ui->detail_item + dir;
          if (cand >= first_left && cand <= last_left) target = cand;
          else if (dir > 0 && first_right >= 0) target = first_right;
        } else if (cur.kind == STOP_EXTRA) {
          int ex_first = ui->detail_item;
          while (ex_first > first_right && stops[ex_first - 1].kind == STOP_EXTRA) ex_first--;
          int ex_last = ui->detail_item;
          while (ex_last + 1 < nstops && stops[ex_last + 1].kind == STOP_EXTRA) ex_last++;
          if (dir < 0) {
            if (ui->detail_item - cols >= ex_first) target = ui->detail_item - cols;
            else if (ex_first > first_right) target = ex_first - 1;
          } else {
            if (ui->detail_item + cols <= ex_last) target = ui->detail_item + cols;
            else if ((cur.index / cols) < (stops[ex_last].index / cols)) target = ex_last;
            else if (ex_last + 1 < nstops) target = ex_last + 1;
          }
        } else if (cur.kind == STOP_LANG) {
          int lang_first = ui->detail_item;
          while (lang_first > first_right && stops[lang_first - 1].kind == STOP_LANG) lang_first--;
          int lang_last = ui->detail_item;
          while (lang_last + 1 < nstops && stops[lang_last + 1].kind == STOP_LANG) lang_last++;
          if (dir < 0) {
            if (lang_first > first_right) target = lang_first - 1;
          } else {
            if (lang_last + 1 < nstops) target = lang_last + 1;
          }
        } else {
          int cand = ui->detail_item + dir;
          if (cand >= first_right && cand < nstops) {
            if (stops[cand].kind == STOP_EXTRA) {
              target = cand;
              for (int i = first_right; i < nstops; i++) {
                if (stops[i].kind == STOP_EXTRA && stops[i].index == ui->extra_sel) {
                  target = i;
                  break;
                }
              }
            } else if (stops[cand].kind == STOP_LANG) {
              target = cand;
              for (int i = first_right; i < nstops; i++) {
                if (stops[i].kind == STOP_LANG && stops[i].index == ui->ins_lang_idx) {
                  target = i;
                  break;
                }
              }
            } else {
              target = cand;
            }
          }
        }
      }

      if (target >= 0 && target != ui->detail_item) {
        ui->detail_item = target;
        ui->ins_reveal_scroll = -1;
        ins_remember_col_stop(ui, stops, nstops, target);
        if (stops[target].kind == STOP_EXTRA) {
          if (ui->extra_sel != stops[target].index && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
          ui->extra_sel = stops[target].index;
          ui->last_sound = DP_UI_SND_TICK;
        } else {
          ui->last_sound = DP_UI_SND_MOVE;
        }
        ins_show_stop(ui, &L, g, stops[target]);
      } else if (!in_left && (ui_keys & DP_UI_DOWN) && L.scroll < L.max_scroll) {
        ui->ins_reveal_scroll = -1;
        int ns = L.scroll + INS_WHEEL_STEP * 2;
        if (ns > L.max_scroll) ns = L.max_scroll;
        ui->ins_scroll = ns;
        ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
        if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)ns;
        ui->last_sound = DP_UI_SND_MOVE;
      } else if (!in_left && (ui_keys & DP_UI_UP) && L.scroll > 0) {
        ui->ins_reveal_scroll = -1;
        int ns = L.scroll - INS_WHEEL_STEP * 2;
        if (ns < 0) ns = 0;
        ui->ins_scroll = ns;
        ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
        if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)ns;
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CATALOG_ACT_NONE;
    }
  } else {
    /* Single-column phone layout: step linearly through stops and scroll at top/bottom */
    int step = (ui_keys & (DP_UI_LEFT | DP_UI_UP)) ? -1 : ((ui_keys & (DP_UI_RIGHT | DP_UI_DOWN)) ? 1 : 0);
    if (step) {
      int next = ui->detail_item + step;
      if (next < 0) next = 0;
      if (next >= nstops) next = nstops - 1;
      if (next != ui->detail_item) {
        ui->detail_item = next;
        ui->ins_reveal_scroll = -1;
        if (stops[next].kind == STOP_EXTRA) {
          if (ui->extra_sel != stops[next].index && ui->motion != DP_MOTION_CALM) ui->ex_anim_ms = MOVE_EXTRA_MS;
          ui->extra_sel = stops[next].index;
          ui->last_sound = DP_UI_SND_TICK;
        } else {
          ui->last_sound = DP_UI_SND_MOVE;
        }
        ins_show_stop(ui, &L, g, stops[next]);
      } else if ((ui_keys & DP_UI_DOWN) && ui->detail_item == nstops - 1) {
        ui->ins_reveal_scroll = -1;
        if (L.scroll < L.max_scroll) {
          int ns = L.scroll + INS_WHEEL_STEP * 2;
          if (ns > L.max_scroll) ns = L.max_scroll;
          ui->ins_scroll = ns;
          ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
          if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)ns;
          ui->last_sound = DP_UI_SND_MOVE;
        } else {
          ui->last_sound = DP_UI_SND_EDGE;
        }
      } else if ((ui_keys & DP_UI_UP) && ui->detail_item == 0) {
        ui->ins_reveal_scroll = -1;
        if (L.scroll > 0) {
          int ns = L.scroll - INS_WHEEL_STEP * 2;
          if (ns < 0) ns = 0;
          ui->ins_scroll = ns;
          ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
          if (ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)ns;
          ui->last_sound = DP_UI_SND_MOVE;
        } else {
          ui->last_sound = DP_UI_SND_EDGE;
        }
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_CATALOG_ACT_NONE;
    }
  }
  if (ui_keys & DP_UI_PLAY) {
    if (ui->ins_is_make && !L.mk_can_play) {
      ui->last_sound = DP_UI_SND_EMPTY;
      return DP_CATALOG_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_SELECT;
    return g->copies_ready ? DP_CATALOG_ACT_PLAY : DP_CATALOG_ACT_SETUP_TO_PLAY;
  }
  if (ui_keys & DP_UI_SECONDARY) {
    if (ui->ins_is_make && !L.mk_can_play) {
      ui->last_sound = DP_UI_SND_EMPTY;
      return DP_CATALOG_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_SELECT;
    return DP_CATALOG_ACT_COPIES;
  }
  if (ui_keys & DP_UI_ACTIVATE) return ins_press(ui, &lay, &L, g, stops[ui->detail_item], profile);
  return DP_CATALOG_ACT_NONE;
}

int dp_catalog_ui_step_input(
  dp_catalog_ui *ui,
  dp_catalog *cat,
  dp_profile *profile,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_game_index
) {
  int act = catalog_ui_step_input_impl(ui, cat, profile, ui_keys, mouse_x, mouse_y, mouse_clicked, out_game_index);
  sync_selected_game_id(ui, cat);
  return act;
}


static int ins_scroll_by(dp_catalog_ui *ui, const dp_catalog *cat, int dy, int immediate) {
  if (!ui || dy == 0 || !cat || ui->pane != DP_CATALOG_VIEW_INSPECT || ui->quit_confirm_open) return 0;
  clamp_state(ui, cat);
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  ins_layout L;
  ins_compute(ui, &cat->games[ui->selected], &lay, &L);
  int next = L.scroll + dy;
  if (next < 0) next = 0;
  if (next > L.max_scroll) next = L.max_scroll;
  if (next == L.scroll) return 0;
  ui->ins_reveal_scroll = -1;
  ui->ins_scroll = next;
  ui->ins_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
  if (immediate || ui->motion == DP_MOTION_CALM) ui->ins_scroll_vis = (double)next;
  return 1;
}

static int grid_scroll_by(dp_catalog_ui *ui, const dp_catalog *cat, int dy, int immediate) {
  if (!ui || dy == 0 || !cat || ui->pane != DP_CATALOG_VIEW_ROW || ui->quit_confirm_open) return 0;
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  if (!is_grid_active(ui, at_sys)) return 0;
  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  int vis_count = count_visible_games(ui, cat, -1, NULL);
  grid_layout gl;
  compute_grid_layout(ui, &lay, vis_count, &gl);
  int next = gl.scroll + dy;
  if (next < 0) next = 0;
  if (next > gl.max_scroll) next = gl.max_scroll;
  if (next == gl.scroll) return 0;
  ui->grid_scroll = next;
  ui->grid_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
  if (immediate || ui->motion == DP_MOTION_CALM) ui->grid_scroll_vis = (double)next;
  return 1;
}

int dp_catalog_ui_scroll_pixels(dp_catalog_ui *ui, const dp_catalog *cat, int dy) {
  if (!ui || dy == 0 || !cat || ui->quit_confirm_open) return 0;
  if (ui->pane == DP_CATALOG_VIEW_INSPECT) return ins_scroll_by(ui, cat, dy, 1);
  return grid_scroll_by(ui, cat, dy, 1);
}

int dp_catalog_ui_scroll_wheel(dp_catalog_ui *ui, const dp_catalog *cat, int wheel_y) {
  if (!ui || wheel_y == 0 || !cat || ui->quit_confirm_open) return 0;
  ui->last_sound = -1;
  clamp_state(ui, cat);

  if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
    /* the page's words move, and on a phone the whole page */
    return ins_scroll_by(ui, cat, wheel_y > 0 ? -INS_WHEEL_STEP : INS_WHEEL_STEP, 0);
  }
  if (ui->osk.open) return 0;

  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);

  if (is_grid_active(ui, at_sys)) {
    return grid_scroll_by(ui, cat, wheel_y > 0 ? -INS_WHEEL_STEP : INS_WHEEL_STEP, 0);
  }

  /* Row wheel pacing matching the site's first launcher: at most one move per 130 ms. */
  if (ui->wheel_has_last && ui->anim_ms < ui->wheel_last_ms + 130u) return 0;

  if (at_sys) {
    if (sys_count <= 1) return 0;
    ui->wheel_has_last = 1;
    ui->wheel_last_ms = ui->anim_ms;
    int delta = wheel_y < 0 ? 1 : -1;
    if (ui->sys_sel + delta < 0 || ui->sys_sel + delta >= sys_count) {
      bump_row(ui, delta);
      return 1;
    }
    ui->sys_sel += delta;
    if (systems[ui->sys_sel].first_game_idx >= 0) ui->selected = systems[ui->sys_sel].first_game_idx;
    ui->last_sound = DP_UI_SND_MOVE;
    return 1;
  }

  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);
  if (vis_count <= 1) {
    vis_list_free(&vl);
    return 0;
  }
  ui->wheel_has_last = 1;
  ui->wheel_last_ms = ui->anim_ms;
  int vpos = find_visible_pos(vl.data, vis_count, ui->selected);
  int next = vpos + (wheel_y < 0 ? 1 : -1);
  if (next < 0 || next >= vis_count) {
    vis_list_free(&vl);
    bump_row(ui, next < 0 ? -1 : 1);
    return 1;
  }
  ui->selected = vl.data[next];
  vis_list_free(&vl);
  sync_selected_game_id(ui, cat);
  ui->detail_item = 0;
  ui->extra_sel = 0;
  ui->ins_scroll = 0;
  dp_catalog_ui_set_note(ui, "", 0);
  ui->last_sound = DP_UI_SND_MOVE;
  return 1;
}

void dp_catalog_ui_scroll_wheel_x(dp_catalog_ui *ui, float wheel_x_px) {
  if (!ui || wheel_x_px == 0.0f) return;
  if (ui->pane != DP_CATALOG_VIEW_ROW || ui->quit_confirm_open || !ui->cat) {
    ui->wheel_x_accum = 0.0f;
    return;
  }
  if (ui->wheel_x_last_ms && ui->anim_ms > ui->wheel_x_last_ms + 250u) {
    ui->wheel_x_accum = 0.0f;
  }
  if ((wheel_x_px > 0.0f && ui->wheel_x_accum < 0.0f) ||
      (wheel_x_px < 0.0f && ui->wheel_x_accum > 0.0f)) {
    ui->wheel_x_accum = 0.0f;
  }
  ui->wheel_x_accum += wheel_x_px;
  ui->wheel_x_last_ms = ui->anim_ms;

  const float thresh = 36.0f;
  if (ui->wheel_x_accum >= thresh || ui->wheel_x_accum <= -thresh) {
    int dir = (ui->wheel_x_accum > 0.0f) ? 1 : -1;
    if (dp_catalog_ui_scroll_wheel(ui, ui->cat, -dir)) {
      ui->wheel_x_accum = 0.0f;
    } else if (ui->wheel_x_accum > thresh) {
      ui->wheel_x_accum = thresh;
    } else if (ui->wheel_x_accum < -thresh) {
      ui->wheel_x_accum = -thresh;
    }
  }
}

int dp_catalog_ui_drag(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  int mouse_x,
  int mouse_y,
  int mouse_down,
  int *out_suppress_click
) {
  if (out_suppress_click) *out_suppress_click = 0;
  if (!ui) return 0;
  if (cat) ui->cat = cat;
  ui->last_sound = -1;
  int next_down = mouse_down ? 1 : 0;
  if (mouse_x >= 0 && mouse_y >= 0 &&
      (mouse_x != ui->prev_mouse_x || mouse_y != ui->prev_mouse_y || next_down != ui->mouse_down)) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
    ui->prev_mouse_x = mouse_x;
    ui->prev_mouse_y = mouse_y;
    ui->hover_anim_ms = 200u;
  } else if (mouse_x < 0 || mouse_y < 0) {
    ui->hover_x = -1;
    ui->hover_y = -1;
  }
  ui->mouse_down = next_down;
  ui->osk.mouse_down = next_down;
  if (!cat || ui->pane != DP_CATALOG_VIEW_ROW || ui->quit_confirm_open) {
    ui->drag_active = 0;
    ui->drag_moved = 0;
    return 0;
  }

  catalog_layout lay;
  compute_layout(ui, cat, &lay);
  if (ui->osk.open && dp_osk_ui_contains_point(&ui->osk, lay.w, lay.h, lay.h - lay.bot_h - 6, mouse_x, mouse_y)) {
    if (!mouse_down) {
      ui->drag_active = 0;
      ui->drag_moved = 0;
    }
    return 0;
  }
  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);

  /* Vertical touch/pointer drag scrolling in Grid View */
  if (is_grid_active(ui, at_sys)) {
    grid_layout gl;
    compute_grid_layout(ui, &lay, vis_count, &gl);
    vis_list_free(&vl);
    if (gl.max_scroll <= 0) {
      ui->drag_active = 0;
      ui->drag_moved = 0;
      return 0;
    }
    if (mouse_down) {
      if (!ui->drag_active) {
        if (mouse_y >= gl.band_y0 && mouse_y < gl.band_y1 && mouse_x >= 0 && mouse_x < lay.w) {
          ui->drag_active = 1;
          ui->drag_moved = 0;
          ui->drag_start_x = mouse_x;
          ui->drag_start_y = mouse_y;
          ui->drag_start_cam_x = (float)gl.scroll;
        }
        return 0;
      }
      int dx = mouse_x - ui->drag_start_x;
      int dy = mouse_y - ui->drag_start_y;
      int adx = dx < 0 ? -dx : dx;
      int ady = dy < 0 ? -dy : dy;
      if (!ui->drag_moved) {
        if (ady < 8 || ady < adx) return 0;
        ui->drag_moved = 1;
      }
      int next_s = js_round((double)ui->drag_start_cam_x - (double)dy);
      if (next_s < 0) next_s = 0;
      if (next_s > gl.max_scroll) next_s = gl.max_scroll;
      ui->grid_scroll = next_s;
      ui->grid_scroll_vis = (double)next_s;
      ui->grid_scroll_thumb_ms = INS_SCROLL_THUMB_MS;
      return 1;
    }
    if (ui->drag_active) {
      int was_moved = ui->drag_moved;
      ui->drag_active = 0;
      ui->drag_moved = 0;
      if (was_moved && out_suppress_click) *out_suppress_click = 1;
    }
    return 0;
  }

  int count = at_sys ? sys_count : vis_count;
  if (count <= 1) {
    vis_list_free(&vl);
    ui->drag_active = 0;
    ui->drag_moved = 0;
    return 0;
  }

  double drag_span = (double)lay.card_w * 0.8;
  if (drag_span < 40.0) drag_span = 40.0;
  int cur_sel = at_sys ? ui->sys_sel : find_visible_pos(vl.data, vis_count, ui->selected);
  if (cur_sel < 0) cur_sel = 0;

  if (mouse_down) {
    if (!ui->drag_active) {
      int min_y = lay.shelf_show ? (lay.shelf_y + lay.shelf_h + 3) : lay.top_h;
      if (mouse_y >= min_y && mouse_y < lay.h - lay.bot_h && mouse_x >= 0 && mouse_x < lay.w) {
        ui->drag_active = 1;
        ui->drag_moved = 0;
        ui->drag_start_x = mouse_x;
        ui->drag_start_y = mouse_y;
        ui->drag_last_x = mouse_x;
        ui->drag_start_sel = cur_sel;
        ui->drag_start_cam_x = ui->cam_x;
        ui->drag_start_frac = (double)cur_sel;
        ui->drag_frac = (double)cur_sel;
        ui->drag_v = 0.0;
        ui->drag_last_ms = ui->anim_ms;
      }
      vis_list_free(&vl);
      return 0;
    }
    int dx = mouse_x - ui->drag_start_x;
    int dy = mouse_y - ui->drag_start_y;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;
    if (!ui->drag_moved) {
      if (adx < 8 || adx < ady) {
        vis_list_free(&vl);
        return 0;
      }
      ui->drag_moved = 1;
      if (ui->search_active && ui->search_query[0]) ui->search_in_results = 1;
    }
    double dt = (ui->anim_ms > ui->drag_last_ms) ? (double)(ui->anim_ms - ui->drag_last_ms) : 16.0;
    if (mouse_x != ui->drag_last_x || ui->anim_ms > ui->drag_last_ms) {
      double alpha = 1.0 - exp(-dt / 55.0);
      double inst_v = (double)(mouse_x - ui->drag_last_x) / dt;
      ui->drag_v = (1.0 - alpha) * ui->drag_v + alpha * inst_v;
      ui->drag_last_x = mouse_x;
      ui->drag_last_ms = ui->anim_ms;
    }
    /* Match the site's first launcher: frac = start - dx / (S * 0.8), rubber-banded by 0.3 past either end. */
    double max_f = (double)(count - 1);
    double frac = ui->drag_start_frac - (double)dx / drag_span;
    if (frac < 0.0) frac *= 0.3;
    if (frac > max_f) frac = max_f + (frac - max_f) * 0.3;
    ui->drag_frac = frac;
    ui->cam_x = (float)(frac * (double)lay.card_step);

    int nearest = js_round(frac);
    if (nearest < 0) nearest = 0;
    if (nearest >= count) nearest = count - 1;
    if (nearest != cur_sel) {
      if (at_sys) {
        ui->sys_sel = nearest;
        if (systems[nearest].first_game_idx >= 0) ui->selected = systems[nearest].first_game_idx;
      } else {
        ui->selected = vl.data[nearest];
        sync_selected_game_id(ui, cat);
        ui->detail_item = 0;
        ui->extra_sel = 0;
        ui->ins_scroll = 0;
        dp_catalog_ui_set_note(ui, "", 0);
      }
      ui->last_sound = DP_UI_SND_MOVE;
    }
    vis_list_free(&vl);
    return 1;
  }

  if (ui->drag_active) {
    int was_moved = ui->drag_moved;
    ui->drag_active = 0;
    ui->drag_moved = 0;
    if (was_moved) {
      if (out_suppress_click) *out_suppress_click = 1;
      /* Match the site's first launcher endDrag(): fling = clamp((-v * 260) / (S * 0.8), -3, 3). */
      double fling = (-ui->drag_v * 260.0) / drag_span;
      if (fling < -3.0) fling = -3.0;
      if (fling > 3.0) fling = 3.0;
      int goal = js_round(ui->drag_frac + fling);
      if (goal < 0) goal = 0;
      if (goal >= count) goal = count - 1;
      int snapped_same = (goal == cur_sel);
      if (!snapped_same) {
        if (at_sys) {
          ui->sys_sel = goal;
          if (systems[goal].first_game_idx >= 0) ui->selected = systems[goal].first_game_idx;
        } else {
          ui->selected = vl.data[goal];
          sync_selected_game_id(ui, cat);
          ui->detail_item = 0;
          ui->extra_sel = 0;
          ui->ins_scroll = 0;
          dp_catalog_ui_set_note(ui, "", 0);
        }
        ui->last_sound = DP_UI_SND_MOVE;
      }
      float goal_cam = (float)goal * (float)lay.card_step;
      if (ui->motion == DP_MOTION_CALM) {
        ui->cam_x = ui->cam_from = ui->cam_to = ui->cam_last = goal_cam;
        ui->cam_dur = MOVE_ROW_MS;
        ui->cam_ms = MOVE_ROW_MS;
      } else {
        ui->cam_from = ui->cam_x;
        ui->cam_to = goal_cam;
        ui->cam_last = ui->cam_x;
        ui->cam_ms = 0u;
        if (snapped_same) {
          double dist = fabs(ui->drag_frac - (double)goal);
          if (dist > 1.0) dist = 1.0;
          ui->cam_dur = 160u + (uint32_t)js_round(dist * 100.0);
        } else {
          ui->cam_dur = MOVE_ROW_MS;
        }
        if (goal != ui->drag_start_sel) ui->grab_ms = 1u;
      }
    }
  }
  vis_list_free(&vl);
  return 0;
}

void dp_catalog_ui_reclamp(dp_catalog_ui *ui, const dp_catalog *cat) {
  if (!ui) return;
  const dp_catalog *prev_cat = ui->cat;
  int old_sel = ui->selected;
  char keep_id[128];
  snprintf(keep_id, sizeof keep_id, "%s", ui->selected_game_id);
  if (!keep_id[0] && cat && old_sel >= 0 && (uint32_t)old_sel < cat->count) {
    snprintf(keep_id, sizeof keep_id, "%.127s", cat->games[old_sel].game_id);
  }

  ui->cat = cat;

  scaled_forget();
  /* Invalidate thumbnail slots whose source pixel pointers are no longer present in `cat` */
  for (int i = 0; i < DP_CATALOG_THUMB_SLOTS; i++) {
    const uint32_t *sp = ui->thumb_cache[i].src_pixels;
    if (!sp) continue;
    int alive = 0;
    if (cat) {
      for (uint32_t gi = 0u; gi < cat->count && !alive; gi++) {
        const dp_media_clip *pr = &cat->games[gi].preview;
        for (uint32_t fi = 0u; fi < pr->frame_count; fi++) {
          if (pr->frames[fi].pixels == sp) {
            alive = 1;
            break;
          }
        }
      }
    }
    if (!alive) memset(&ui->thumb_cache[i], 0, sizeof ui->thumb_cache[i]);
  }

  int matched_idx = -1;
  if (cat && keep_id[0]) {
    for (uint32_t i = 0u; i < cat->count; i++) {
      if (strcmp(cat->games[i].game_id, keep_id) == 0) {
        matched_idx = (int)i;
        break;
      }
    }
  }
  if (matched_idx >= 0) {
    ui->selected = matched_idx;
  }

  if (prev_cat != cat || (matched_idx >= 0 && matched_idx != old_sel) ||
      (cat && clip_active(&ui->clip_now) && (ui->clip_now.game < 0 || (uint32_t)ui->clip_now.game >= cat->count))) {
    dp_catalog_ui_clips_off(ui);
    ui->clip_still_game = -1;
  }

  sync_shelf_defaults(ui, cat);
  clamp_state(ui, cat);

  if (ui->pane == DP_CATALOG_VIEW_INSPECT) {
    if (matched_idx < 0 || !cat || cat->count == 0u) {
      ui->pane = DP_CATALOG_VIEW_ROW;
    } else {
      ui->page_game = ui->selected;
    }
  }

  if (matched_idx >= 0 && matched_idx != old_sel) {
    catalog_layout lay;
    compute_layout(ui, cat, &lay);
    console_entry systems[MAX_FILTER_CONSOLES];
    int sys_count = 0;
    float tx = 0.0f;
    if (is_at_systems_level(ui, cat, systems, &sys_count)) {
      tx = (float)ui->sys_sel * (float)lay.card_step;
    } else {
      int vpos = 0;
      (void)count_visible_games(ui, cat, ui->selected, &vpos);
      if (vpos < 0) vpos = 0;
      tx = (float)vpos * (float)lay.card_step;
    }
    ui->cam_x = ui->cam_from = ui->cam_to = ui->cam_last = tx;
  }
}

void dp_catalog_ui_describe_row(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  char *out_system,
  size_t out_system_sz,
  char *out_sel_kind,
  size_t out_sel_kind_sz,
  char *out_sel_id,
  size_t out_sel_id_sz,
  int *out_slot_count
) {
  if (out_system && out_system_sz > 0u) out_system[0] = '\0';
  if (out_sel_kind && out_sel_kind_sz > 0u) snprintf(out_sel_kind, out_sel_kind_sz, "empty");
  if (out_sel_id && out_sel_id_sz > 0u) out_sel_id[0] = '\0';
  if (out_slot_count) *out_slot_count = 1;
  if (!ui) return;

  if (out_system && out_system_sz > 0u && ui->in_system_view && ui->filter_console[0] && !ui->search_query[0]) {
    snprintf(out_system, out_system_sz, "%s", ui->filter_console);
  }

  console_entry systems[MAX_FILTER_CONSOLES];
  int sys_count = 0;
  int at_sys = is_at_systems_level(ui, cat, systems, &sys_count);
  vis_list vl;
  int vis_count = vis_list_collect(&vl, ui, cat);

  if (at_sys && sys_count > 0) {
    int si = (ui->sys_sel >= 0 && ui->sys_sel < sys_count) ? ui->sys_sel : 0;
    if (out_slot_count) *out_slot_count = sys_count;
    if (strcmp(systems[si].id, "_start") == 0) {
      if (out_sel_kind && out_sel_kind_sz > 0u) snprintf(out_sel_kind, out_sel_kind_sz, "start");
      if (out_sel_id && out_sel_id_sz > 0u) snprintf(out_sel_id, out_sel_id_sz, "start");
    } else {
      if (out_sel_kind && out_sel_kind_sz > 0u) snprintf(out_sel_kind, out_sel_kind_sz, "system");
      if (out_sel_id && out_sel_id_sz > 0u) snprintf(out_sel_id, out_sel_id_sz, "%s", systems[si].id);
    }
    vis_list_free(&vl);
    return;
  }

  if (vis_count > 0 && cat) {
    int vpos = find_visible_pos(vl.data, vis_count, ui->selected);
    int gi = vl.data[vpos];
    if (out_slot_count) *out_slot_count = vis_count;
    if (out_sel_kind && out_sel_kind_sz > 0u) snprintf(out_sel_kind, out_sel_kind_sz, "game");
    if (out_sel_id && out_sel_id_sz > 0u) snprintf(out_sel_id, out_sel_id_sz, "%s", cat->games[gi].game_id);
  }
  vis_list_free(&vl);
}
