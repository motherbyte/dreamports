/*
 * Pure-C11 Dreamports About screen matching src/components/AboutCard.astro
 * and src/styles/global.css (.card-about, .about, .about-nav, .about-text).
 * Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "about_ui.h"
#include "canvas.h"
#include "font.h"
#include "tokens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ABOUT_WHEEL_STEP 48
#define ABOUT_SCROLL_THUMB_MS 900u
#define ABOUT_MAX_LINKS 96
#define ABOUT_MAX_LINES 32

#define VIEW_MENU_FADE_MS DP_TOK_MS_VIEW_MENU_FADE_CARD
#define VIEW_PART_WAIT_MS DP_TOK_MS_VIEW_PART_WAIT
#define VIEW_PART_IN_MS DP_TOK_MS_VIEW_PART_IN
#define VIEW_OPEN_ALL_MS (VIEW_PART_WAIT_MS * 3u + VIEW_PART_IN_MS)
#define VIEW_PART_OUT_MS DP_TOK_MS_VIEW_PART_OUT
#define VIEW_CALM_IN_MS DP_TOK_MS_VIEW_CALM_IN
#define VIEW_CALM_OUT_MS DP_TOK_MS_VIEW_CALM_OUT

typedef enum about_block_kind {
  BLK_HEADING = 0,
  BLK_PARA = 1,
  BLK_STEP = 2,
  BLK_BULLET = 3
} about_block_kind;

typedef struct about_block {
  int sec;
  int kind;
  int step_num;
  const char *text; /* supports **ink** and [label|url] inline tokens */
} about_block;

static const char *const ABOUT_SEC_LABELS[DP_ABOUT_SEC_COUNT] = {
  "What a Dreamport is",
  "Bring your own game",
  "Not affiliated",
  "For rights holders",
  "For publishers",
  "Labels",
  "Your privacy",
  "Credits",
  "Get in touch"
};

static const about_block ABOUT_BLOCKS[] = {
  { DP_ABOUT_SEC_DREAMPORT, BLK_HEADING, 0, "What a Dreamport is" },
  { DP_ABOUT_SEC_DREAMPORT, BLK_PARA, 0,
    "dreamports.net is a home for enhanced fan ports of classic games, made by a fan, for fans." },
  { DP_ABOUT_SEC_DREAMPORT, BLK_PARA, 0,
    "A Dreamport is the port fans always dreamed of: the game you remember, with the extras you wished it had." },

  { DP_ABOUT_SEC_OWN_GAME, BLK_HEADING, 0, "Bring your own game" },
  { DP_ABOUT_SEC_OWN_GAME, BLK_PARA, 0,
    "Dreamports never hosts game files: no ROMs, no game data and nothing taken from a game. It only lists projects that ask you to use your own legal copy, and before every play or download link it asks you to confirm that you are." },
  { DP_ABOUT_SEC_OWN_GAME, BLK_STEP, 1, "You own the game, on a cartridge, a disc or from a store." },
  { DP_ABOUT_SEC_OWN_GAME, BLK_STEP, 2, "You copy it to your computer. That copy is called a ROM, or a game dump." },
  { DP_ABOUT_SEC_OWN_GAME, BLK_STEP, 3, "The port reads your copy on your device, and never uploads it." },

  { DP_ABOUT_SEC_LEGAL, BLK_HEADING, 0, "Not affiliated" },
  { DP_ABOUT_SEC_LEGAL, BLK_PARA, 0,
    "Dreamports is an unofficial fan project. It is not affiliated with, endorsed by or sponsored by Sega, Nintendo or any other publisher. Game names and trademarks belong to their owners, and appear here only to say which game a project works with." },
  { DP_ABOUT_SEC_LEGAL, BLK_PARA, 0,
    "The site's own design never uses publishers' logos, box art or characters. Pictures of games are only short, silent captures of them being played." },

  { DP_ABOUT_SEC_RIGHTS, BLK_HEADING, 0, "For rights holders" },
  { DP_ABOUT_SEC_RIGHTS, BLK_PARA, 0,
    "If you hold the rights to a game and want something on Dreamports taken down, write to [hello@dreamports.net|mailto:hello@dreamports.net?subject=Rights%20notice], with \"Rights notice\" in the subject. Say which game and what you'd like removed, who you are or whom you act for, and how to reach you. You can also send a notice through [GitHub|https://docs.github.com/en/site-policy/content-removal-policies/guide-to-submitting-a-dmca-takedown-notice], where the source code lives." },
  { DP_ABOUT_SEC_RIGHTS, BLK_PARA, 0,
    "Every game here lives in a folder of its own, so the Dreamports team can take it off dreamports.net and out of the source code in one change, usually within one business day. The team answers every notice, and never makes the sender's details public. [How a notice is handled|https://github.com/motherbyte/dreamports/blob/main/docs/RIGHTS.md] has the details." },
  { DP_ABOUT_SEC_RIGHTS, BLK_PARA, 0,
    "Clips that show the original game next to a Dreamport, to prove it plays the same, appear only in the source code's pull requests on GitHub, never on dreamports.net. To have one removed, say so on it or write to the address above." },

  { DP_ABOUT_SEC_PUBLISHERS, BLK_HEADING, 0, "For publishers" },
  { DP_ABOUT_SEC_PUBLISHERS, BLK_PARA, 0,
    "If you hold the rights to a classic game, the Dreamports team would like to make its Dreamport with you: rebuilt to run on every device strong enough for it, proven to play like the original, and released only under your license and with your approval." },
  { DP_ABOUT_SEC_PUBLISHERS, BLK_PARA, 0,
    "Write to [hello@dreamports.net|mailto:hello@dreamports.net?subject=Working%20together] with \"Working together\" in the subject. Say which game, who you are or whom you act for, and what you have in mind. Nothing about the conversation is made public until you agree. [Working with publishers|https://github.com/motherbyte/dreamports/blob/main/docs/PUBLISHERS.md] explains what the team offers and how it goes." },

  { DP_ABOUT_SEC_LABELS, BLK_HEADING, 0, "Labels" },
  { DP_ABOUT_SEC_LABELS, BLK_PARA, 0,
    "Labels are the faint pictures that drift behind the menu. Anyone can ask for one, for free: a picture of exactly 240 by 60 pixels, filled with anything you like that's fit for everyone to see, such as your art, your studio or a project you love. It stays up for 30 days." },
  { DP_ABOUT_SEC_LABELS, BLK_PARA, 0,
    "To ask, write to [hello@dreamports.net|mailto:hello@dreamports.net?subject=Label] with \"Label\" in the subject, and attach your picture as a PNG. A person from the Dreamports team looks at every label before it goes up, and turns down anything hateful, sexual, violent or misleading, anything that isn't yours to share, and any game art, publishers' logos or characters. A label is a still picture and never a link, and the team never makes your email address public." },
  { DP_ABOUT_SEC_LABELS, BLK_PARA, 0,
    "A label appears only because someone asked for it. Every other place shows a small pixel-art scene the site draws itself, such as whales at sea, a castle or a rocket launch, each one different, and a few invite you to put your own art or brand there. The rows stand still when you pick calm motion in Settings." },

  { DP_ABOUT_SEC_PRIVACY, BLK_HEADING, 0, "Your privacy" },
  { DP_ABOUT_SEC_PRIVACY, BLK_PARA, 0,
    "Nothing follows you around the web. The pictures behind the menu are free labels people asked for and the site's own scenes, not paid ads: they come from dreamports.net itself, know nothing about you and aren't links. Your menu choices (menu sounds, appearance, motion, transition, logo pose and colour, and early Dreamports) stay on your device, and \"Forget my choices\" in Settings clears them at any time." },
  { DP_ABOUT_SEC_PRIVACY, BLK_PARA, 0,
    "A [profile|profile:] is up to you, for players aged 13 or older. It keeps the name you pick, your achievements with the day you earned each one, and only the id that your sign-in service gives it. Cloud sync stays off unless you switch it on and sign in, and your saves, remembered copy paths, and controls stay locally on your device. Your profile is private unless you make it public. On [its page|https://dreamports.net/account/] you can download everything it keeps, or delete it for good." },
  { DP_ABOUT_SEC_PRIVACY, BLK_PARA, 0,
    "When something in a game looks wrong, \"Report a problem\" sends only what you just played: the buttons you pressed since the game started, which reason you picked, and your pre-session save so we can play the same thing again. It sends no game files, no message and nothing else about you, and only when you press Send. If you're signed in, your sign-in goes with it to keep robots out, and isn't kept. If not, your browser opens to send it, where [Cloudflare Turnstile|https://www.cloudflare.com/products/turnstile/] checks that you're a person. Reports are deleted after 90 days." },

  { DP_ABOUT_SEC_CREDITS, BLK_HEADING, 0, "Credits" },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**The site.** Made by [Nahuel Genchi|https://github.com/NahuelGenchi]. Its [source code|https://github.com/motherbyte/dreamports] is free to reuse under the MIT License, with a read-only mirror on [Codeberg|https://codeberg.org/dreamports/dreamports] and a peer-to-peer backup on Radicle." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**Type.** Set in [Monocraft|https://github.com/IdreesInc/Monocraft] by Idrees Hassan, under the [SIL Open Font License|https://dreamports.net/licenses/monocraft-OFL.txt]." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**Icons.** From [Pixelarticons|https://github.com/halfmage/pixelarticons] by Gerrit Halfmann, under the [MIT License|https://dreamports.net/licenses/pixelarticons-MIT.txt]." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**Systems.** The drawings of the consoles come from the single-colour icons of [RetroArch's assets|https://github.com/libretro/retroarch-assets] by their contributors, under the [Creative Commons Attribution 4.0 License|https://creativecommons.org/licenses/by/4.0/]. Only their shapes are kept, in the site's own colours." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**Sign-in marks.** The Google, Discord, Steam and GitHub marks belong to their companies. Discord's, Steam's and GitHub's come from [Simple Icons|https://simpleicons.org/]." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**The star.** Drawn by Narik, from [Pixel Art Animated Star|https://soulofkiran.itch.io/pixel-art-animated-star]." },
  { DP_ABOUT_SEC_CREDITS, BLK_BULLET, 0,
    "**The menu's sounds.** Made for Dreamports, and synthesized directly on your device." },

  { DP_ABOUT_SEC_CONTACT, BLK_HEADING, 0, "Get in touch" },
  { DP_ABOUT_SEC_CONTACT, BLK_PARA, 0,
    "To report a problem or share an idea, open an [issue on GitHub|https://github.com/motherbyte/dreamports/issues/new?template=work-item.yml]. It takes a free GitHub account, and you don't need to be a developer to fill it in. Please never attach game files." },
  { DP_ABOUT_SEC_CONTACT, BLK_PARA, 0,
    "For anything else, write to [hello@dreamports.net|mailto:hello@dreamports.net]." }
};

#define ABOUT_BLOCK_COUNT ((int)(sizeof(ABOUT_BLOCKS) / sizeof(ABOUT_BLOCKS[0])))

typedef struct about_link_hit {
  int x, y, w, h; /* document-space y inside prose column */
  const char *url;
  int url_len;
  int group;      /* logical link id shared across wrapped pieces of the same link */
} about_link_hit;

typedef struct about_layout {
  int w, h;
  int top_h, bot_h;
  int band_y, band_h;
  int strip_h;
  int prose_band_y, prose_band_h;
  int narrow;
  int col_x, col_w;
  int nav_x, nav_w;
  int title_y;
  int nav_y[DP_ABOUT_SEC_COUNT];
  int nav_h;
  int nav_max_scroll;
  int strip_x[DP_ABOUT_SEC_COUNT];
  int strip_w[DP_ABOUT_SEC_COUNT];
  int strip_total_w;
  int div_x;
  int prose_x, prose_w;
  int sec_y[DP_ABOUT_SEC_COUNT];
  int content_h;
  int max_scroll;
  int corner_y, corner_h, back_x, back_w;
  dp_ui_status_box status;
  about_link_hit links[ABOUT_MAX_LINKS];
  int link_count;
  int link_groups;
} about_layout;

static int pt_in(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static uint32_t about_rgba_alpha(uint32_t c, uint8_t a) {
  return (c & 0x00FFFFFFu) | ((uint32_t)a << 24);
}

static uint32_t about_blend_rgb(uint32_t bg, uint32_t fg, uint8_t alpha) {
  if (alpha == 0u) return bg;
  if (alpha == 255u) return fg;
  uint32_t a = alpha;
  uint32_t inv = 255u - a;
  uint32_t r = ((fg & 0xFFu) * a + (bg & 0xFFu) * inv + 127u) / 255u;
  uint32_t g = (((fg >> 8) & 0xFFu) * a + ((bg >> 8) & 0xFFu) * inv + 127u) / 255u;
  uint32_t b = (((fg >> 16) & 0xFFu) * a + ((bg >> 16) & 0xFFu) * inv + 127u) / 255u;
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static int about_measure_n(dp_font_style style, const char *s, int len) {
  char tmp[256];
  if (len <= 0) return 0;
  if (len >= (int)sizeof tmp) len = (int)sizeof tmp - 1;
  memcpy(tmp, s, (size_t)len);
  tmp[len] = '\0';
  return dp_font_measure(style, tmp);
}

static void about_draw_n(uint32_t *fb, int fw, int fh, int x, int y, dp_font_style style, uint32_t col, const char *s, int len) {
  char tmp[256];
  if (!fb || len <= 0) return;
  if (len >= (int)sizeof tmp) len = (int)sizeof tmp - 1;
  memcpy(tmp, s, (size_t)len);
  tmp[len] = '\0';
  dp_font_draw(fb, fw, fh, x, y, style, col, tmp);
}

/*
 * Flows and optionally draws a rich inline paragraph supporting **strong** (pal->ink)
 * and [label|url] (pal->blue + underline, recorded into L->links when record_links != 0).
 * Returns the number of wrapped lines (>= 1).
 */
static int about_rich_pass(
  const char *text,
  int x0,
  int doc_y0,
  int max_w,
  int line_h,
  dp_font_style style,
  uint32_t *cb,
  int fw,
  int fh,
  int sy_off,
  const dp_theme_palette *pal,
  about_layout *L,
  int *io_groups,
  int record_links,
  int focused_group,
  int hov_group,
  int pressed,
  int keyed
) {
  if (!text || !text[0] || max_w <= 20) return 1;
  int sp_w = dp_font_measure(style, " ");
  int top = dp_font_line_top(style, line_h);
  int base_off = dp_font_baseline(style) + 3;
  int line = 0;
  int pen = 0;
  int need_sp = 0;
  const char *p = text;

  while (*p) {
    if (*p == ' ') {
      if (pen > 0) need_sp = 1;
      while (*p == ' ') p++;
      continue;
    }

    int kind = 0; /* 0 dim, 1 strong (ink), 2 link (blue + underline) */
    const char *seg_start = p;
    const char *seg_end = p;
    const char *url = NULL;
    int url_len = 0;
    int link_group = -1;

    if (p[0] == '*' && p[1] == '*') {
      const char *close = strstr(p + 2, "**");
      if (close) {
        kind = 1;
        seg_start = p + 2;
        seg_end = close;
        p = close + 2;
      }
    } else if (p[0] == '[') {
      const char *bar = strchr(p + 1, '|');
      const char *rb = bar ? strchr(bar + 1, ']') : NULL;
      if (bar && rb) {
        kind = 2;
        seg_start = p + 1;
        seg_end = bar;
        url = bar + 1;
        url_len = (int)(rb - url);
        p = rb + 1;
        if (io_groups) {
          link_group = (*io_groups)++;
        }
      }
    }
    if (kind == 0) {
      while (*p && *p != ' ' && !(p[0] == '*' && p[1] == '*') && *p != '[') p++;
      seg_end = p;
    }

    /* Flow word-by-word within [seg_start, seg_end), keeping trailing punctuation attached. */
    int active_hit = -1;
    int fl_active = 0;
    int fl_x0 = 0, fl_x1 = 0, fl_y = 0;
    int draw_link_focus = (cb && pal && kind == 2 && keyed && focused_group >= 0 && link_group == focused_group);
    const char *q = seg_start;
    while (q < seg_end) {
      if (*q == ' ') {
        if (pen > 0) need_sp = 1;
        while (q < seg_end && *q == ' ') q++;
        continue;
      }
      const char *ws = q;
      while (q < seg_end && *q != ' ') q++;
      int wlen = (int)(q - ws);
      int ww = about_measure_n(style, ws, wlen);
      int add_sp = (pen > 0 && need_sp) ? sp_w : 0;

      /* Keep trailing punctuation attached to the word just before it when wrapping. */
      int punct_w = 0;
      if (q == seg_end && (*p == '.' || *p == ',' || *p == ';' || *p == ':' || *p == ')')) {
        punct_w = about_measure_n(style, p, 1);
      }

      if (pen > 0 && pen + add_sp + ww + punct_w > max_w) {
        if (fl_active) {
          dp_ui_draw_outline(cb, fw, fh, fl_x0, fl_y + 2, fl_x1 - fl_x0, line_h - 4,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
          fl_active = 0;
        }
        line++;
        pen = 0;
        add_sp = 0;
        active_hit = -1;
      }
      int wx = x0 + pen + add_sp;
      int wy_doc = doc_y0 + line * line_h;
      int wy_draw = wy_doc + sy_off;
      int is_hov = (kind == 2 && hov_group >= 0 && link_group == hov_group);
      int ldy = (is_hov && pressed) ? 1 : 0;

      if (kind == 2 && active_hit >= 0 && L && active_hit < L->link_count) {
        /* Extend current line's link hit box across spaces within the same link */
        L->links[active_hit].w = (wx + ww) - L->links[active_hit].x;
        if (cb && pal && add_sp > 0) {
          if (is_hov) {
            dp_ui_fill_rect(cb, fw, fh, wx - add_sp, wy_draw + 1, add_sp, line_h - 2, pal->hover);
          }
          dp_ui_fill_rect(cb, fw, fh, wx - add_sp, wy_draw + top + ldy + base_off, add_sp, is_hov ? 2 : 1, pal->blue);
        }
      } else if (kind == 2 && record_links && L && L->link_count < ABOUT_MAX_LINKS) {
        active_hit = L->link_count++;
        L->links[active_hit].x = wx;
        L->links[active_hit].y = wy_doc;
        L->links[active_hit].w = ww;
        L->links[active_hit].h = line_h;
        L->links[active_hit].url = url;
        L->links[active_hit].url_len = url_len;
        L->links[active_hit].group = link_group;
      }

      if (cb && pal) {
        if (is_hov) {
          dp_ui_fill_rect(cb, fw, fh, wx - 2, wy_draw + 1, ww + 4, line_h - 2, pal->hover);
        }
        uint32_t col = (kind == 2) ? (is_hov ? pal->ink : pal->blue) : ((kind == 1) ? pal->ink : pal->dim);
        about_draw_n(cb, fw, fh, wx, wy_draw + top + ldy, style, col, ws, wlen);
        if (kind == 2) {
          dp_ui_fill_rect(cb, fw, fh, wx, wy_draw + top + ldy + base_off, ww, is_hov ? 2 : 1, pal->blue);
          if (draw_link_focus) {
            if (!fl_active) {
              fl_active = 1;
              fl_x0 = wx;
              fl_y = wy_draw;
            }
            fl_x1 = wx + ww;
          }
        }
      }

      pen += add_sp + ww;
      need_sp = 0;
    }
    if (fl_active) {
      dp_ui_draw_outline(cb, fw, fh, fl_x0, fl_y + 2, fl_x1 - fl_x0, line_h - 4,
                         DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
    }
  }
  return line + 1;
}

static int about_wrap(dp_font_style style, const char *s, int max_w, int st[ABOUT_MAX_LINES], int ln[ABOUT_MAX_LINES]) {
  if (!s || !s[0] || max_w <= 20) return 0;
  int n = 0;
  int len = (int)strlen(s);
  int i = 0;
  while (i < len && n < ABOUT_MAX_LINES) {
    while (i < len && s[i] == ' ') i++;
    if (i >= len) break;
    int ls = i;
    int last_ok = i;
    int cur = i;
    char tmp[512];
    while (cur < len) {
      int wend = cur;
      while (wend < len && s[wend] != ' ') wend++;
      int seg_len = wend - ls;
      if (seg_len >= (int)sizeof(tmp)) seg_len = (int)sizeof(tmp) - 1;
      memcpy(tmp, s + ls, (size_t)seg_len);
      tmp[seg_len] = '\0';
      int mw = dp_font_measure(style, tmp);
      if (mw <= max_w || last_ok == ls) {
        last_ok = wend;
        cur = wend;
        while (cur < len && s[cur] == ' ') cur++;
      } else {
        break;
      }
    }
    if (last_ok <= ls) last_ok = len;
    st[n] = ls;
    ln[n] = last_ok - ls;
    n++;
    i = last_ok;
  }
  return n;
}

static void about_draw_wrapped(
  uint32_t *fb,
  int fw,
  int fh,
  int x,
  int y,
  int max_w,
  int line_h,
  dp_font_style style,
  uint32_t col,
  const char *text
) {
  int st[ABOUT_MAX_LINES], ln[ABOUT_MAX_LINES];
  int n = about_wrap(style, text, max_w, st, ln);
  char buf[512];
  int top = dp_font_line_top(style, line_h);
  for (int i = 0; i < n; i++) {
    int c = ln[i];
    if (c >= (int)sizeof(buf)) c = (int)sizeof(buf) - 1;
    memcpy(buf, text + st[i], (size_t)c);
    buf[c] = '\0';
    dp_font_draw(fb, fw, fh, x, y + i * line_h + top, style, col, buf);
  }
}

static void about_dims(const dp_about_ui *ui, int *out_w, int *out_h) {
  *out_w = (ui && ui->vp_w > 0) ? ui->vp_w : DP_ABOUT_UI_WIDTH;
  *out_h = (ui && ui->vp_h > 0) ? ui->vp_h : DP_ABOUT_UI_HEIGHT;
}

static uint32_t *about_fb(dp_about_ui *ui, int w, int h) {
  if (w == DP_ABOUT_UI_WIDTH && h == DP_ABOUT_UI_HEIGHT && !ui->dyn_pixels) return ui->pixels;
  int need = w * h;
  if (ui->dyn_cap < need) {
    dp_canvas_close(ui->dyn_pixels);
    uint32_t *p = (uint32_t *)realloc(ui->dyn_pixels, (size_t)need * sizeof(uint32_t));
    if (!p) return ui->pixels;
    ui->dyn_pixels = p;
    ui->dyn_cap = need;
  }
  return ui->dyn_pixels;
}

static void about_compute(const dp_about_ui *ui, about_layout *L) {
  memset(L, 0, sizeof *L);
  about_dims(ui, &L->w, &L->h);
  int small = L->w < DP_TOK_BP_NARROW_W;
  L->narrow = (L->w <= DP_TOK_BP_PHONE_W);
  L->top_h = small ? DP_TOK_TOP_BAR_NARROW_H : DP_TOK_TOP_BAR_H;
  L->bot_h = small ? DP_TOK_BOT_BAR_NARROW_H : DP_TOK_BOT_BAR_H;
  L->band_y = L->top_h;
  L->band_h = L->h - L->top_h - L->bot_h;
  if (L->band_h < 80) L->band_h = 80;

  int max_col = L->w < 1120 ? L->w : 1120;
  int pad_x = L->narrow ? DP_TOK_COL_PAD_PHONE_X : DP_TOK_COL_PAD_X;
  L->col_x = (L->w - max_col) / 2 + pad_x;
  L->col_w = max_col - pad_x * 2;
  if (L->col_w < 200) L->col_w = 200;

  if (!L->narrow) {
    L->strip_h = 0;
    L->prose_band_y = L->band_y;
    L->prose_band_h = L->band_h;
    L->nav_x = L->col_x;
    L->nav_w = 232;
    L->div_x = L->nav_x + L->nav_w + 16;
    L->prose_x = L->div_x + 36;
    L->prose_w = L->col_x + L->col_w - L->prose_x - 6;
    if (L->prose_w > 640) L->prose_w = 640;
    if (L->prose_w < 180) L->prose_w = 180;
    L->title_y = L->band_y + 30;
    L->nav_h = 34;
    int ny = L->title_y + 28 + 14;
    for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
      L->nav_y[i] = ny;
      ny += L->nav_h + 4;
    }
    int nav_end = ny + 16;
    int band_end = L->band_y + L->band_h;
    L->nav_max_scroll = (nav_end > band_end) ? (nav_end - band_end) : 0;
  } else {
    L->strip_h = 40;
    L->prose_band_y = L->band_y + L->strip_h;
    L->prose_band_h = L->band_h - L->strip_h;
    if (L->prose_band_h < 40) L->prose_band_h = 40;
    L->nav_x = L->col_x;
    L->nav_w = L->col_w;
    L->div_x = -1;
    L->prose_x = L->col_x;
    L->prose_w = L->col_w;
    L->title_y = 16;
    int sx = 0;
    for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
      int pw = dp_font_measure(DP_FONT_13_5, ABOUT_SEC_LABELS[i]) + 18;
      L->strip_x[i] = sx;
      L->strip_w[i] = pw;
      sx += pw + 8;
    }
    L->strip_total_w = sx > 8 ? (sx - 8) : 0;
  }

  /* Measure prose sections and record clickable inline link boxes */
  int cy = L->narrow ? 54 : 30;
  int st[ABOUT_MAX_LINES], ln[ABOUT_MAX_LINES];
  int seen_sec[DP_ABOUT_SEC_COUNT];
  memset(seen_sec, 0, sizeof seen_sec);

  for (int i = 0; i < ABOUT_BLOCK_COUNT; i++) {
    const about_block *b = &ABOUT_BLOCKS[i];
    if (b->kind == BLK_HEADING) {
      if (i > 0) cy += 30;
      else cy += 2;
      if (b->sec >= 0 && b->sec < DP_ABOUT_SEC_COUNT && !seen_sec[b->sec]) {
        L->sec_y[b->sec] = cy - 16;
        if (L->sec_y[b->sec] < 0) L->sec_y[b->sec] = 0;
        seen_sec[b->sec] = 1;
      }
      int n = about_wrap(DP_FONT_16, b->text, L->prose_w, st, ln);
      if (n < 1) n = 1;
      cy += n * 26;
    } else if (b->kind == BLK_PARA) {
      cy += 10;
      int n = about_rich_pass(b->text, L->prose_x, cy, L->prose_w, 24, DP_FONT_15,
                              NULL, 0, 0, 0, NULL, L, &L->link_groups, 1, -1, -1, 0, 0);
      cy += n * 24;
    } else if (b->kind == BLK_STEP) {
      cy += (b->step_num == 1) ? 14 : 12;
      int n = about_rich_pass(b->text, L->prose_x + 36, cy, L->prose_w - 36, 24, DP_FONT_15,
                              NULL, 0, 0, 0, NULL, L, &L->link_groups, 1, -1, -1, 0, 0);
      cy += n * 24;
    } else if (b->kind == BLK_BULLET) {
      cy += (i > 0 && ABOUT_BLOCKS[i - 1].kind == BLK_BULLET) ? 12 : 14;
      int n = about_rich_pass(b->text, L->prose_x + 24, cy, L->prose_w - 24, 24, DP_FONT_15,
                              NULL, 0, 0, 0, NULL, L, &L->link_groups, 1, -1, -1, 0, 0);
      cy += n * 24;
    }
  }
  L->content_h = cy + DP_TOK_FADE_PROSE_BOT_PX;
  L->max_scroll = L->content_h > L->prose_band_h ? (L->content_h - L->prose_band_h) : 0;

  L->corner_h = DP_TOK_CORNER_H;
  L->corner_y = L->h - L->bot_h + (L->bot_h - L->corner_h) / 2;
  L->back_x = DP_TOK_COL_PAD_NARROW_X;
  L->back_w = dp_ui_corner_width_for(DP_HINT_BACK, ui->input_mode);
  dp_ui_status_layout_for(L->w, L->top_h, ui->pad_connected, ui->input_mode, &L->status);
}

static void about_sync_scroll_vis(dp_about_ui *ui, const about_layout *L) {
  if (ui->scroll_px < 0) ui->scroll_px = 0;
  if (ui->scroll_px > L->max_scroll) ui->scroll_px = L->max_scroll;
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM || ui->scroll_px != ui->last_scroll_target) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
  if (ui->scroll_vis < 0.0) ui->scroll_vis = 0.0;
  if (ui->scroll_vis > (double)L->max_scroll) ui->scroll_vis = (double)L->max_scroll;
}

static void about_set_scroll_target(dp_about_ui *ui, const about_layout *L, int target) {
  if (target < 0) target = 0;
  if (target > L->max_scroll) target = L->max_scroll;
  int changed = (target != ui->scroll_px);
  ui->scroll_px = target;
  ui->last_scroll_target = target;
  if (changed && L->max_scroll > 0) {
    ui->scroll_thumb_ms = ABOUT_SCROLL_THUMB_MS;
  }
  if (!ui->scroll_ticked || ui->motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)target;
  }
}

static int about_vis_scroll(const dp_about_ui *ui, const about_layout *L) {
  int v = ui->scroll_ticked ? (int)floor(ui->scroll_vis + 0.5) : ui->scroll_px;
  if (v < 0) v = 0;
  if (v > L->max_scroll) v = L->max_scroll;
  return v;
}

static void about_sync_active_from_scroll(dp_about_ui *ui, const about_layout *L) {
  int cur = 0;
  for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
    if (L->sec_y[i] <= ui->scroll_px + 32) cur = i;
  }
  if (L->max_scroll > 0 && ui->scroll_px >= L->max_scroll - 4) cur = DP_ABOUT_SEC_COUNT - 1;
  ui->active_sec = cur;
}

static void about_ensure_strip_visible(dp_about_ui *ui, const about_layout *L) {
  if (!ui || !L || !L->narrow) return;
  int max_sx = L->strip_total_w > L->col_w ? (L->strip_total_w - L->col_w) : 0;
  if (max_sx <= 0) {
    ui->strip_scroll = 0;
    return;
  }
  int px0 = L->strip_x[ui->active_sec];
  int px1 = px0 + L->strip_w[ui->active_sec];
  if (px0 - ui->strip_scroll < 4) ui->strip_scroll = px0 - 4;
  if (px1 - ui->strip_scroll > L->col_w - 4) ui->strip_scroll = px1 - (L->col_w - 4);
  if (ui->strip_scroll < 0) ui->strip_scroll = 0;
  if (ui->strip_scroll > max_sx) ui->strip_scroll = max_sx;
}

static int about_hovered_link_group(const dp_about_ui *ui, const about_layout *L, int vis_scroll) {
  if (!ui || !L) return -1;
  if (ui->hover_x < 0 || ui->hover_y < L->prose_band_y || ui->hover_y >= L->prose_band_y + L->prose_band_h) {
    return -1;
  }
  int doc_y = (ui->hover_y - L->prose_band_y) + vis_scroll;
  for (int i = 0; i < L->link_count; i++) {
    if (pt_in(ui->hover_x, doc_y, L->links[i].x, L->links[i].y, L->links[i].w, L->links[i].h)) {
      return L->links[i].group;
    }
  }
  return -1;
}

static void about_draw_prose(
  const dp_about_ui *ui,
  const about_layout *L,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  int W = L->w;
  int clip_y0 = L->prose_band_y;
  int clip_h = L->prose_band_h;
  if (clip_h <= 0) return;
  uint32_t *cb = fb + (size_t)clip_y0 * (size_t)W;
  int vis_scroll = about_vis_scroll(ui, L);
  int sy_off = -vis_scroll;
  int hov_group = about_hovered_link_group(ui, L, vis_scroll);

  if (L->narrow) {
    dp_font_draw(cb, W, clip_h, L->col_x, 16 + sy_off + dp_font_line_top(DP_FONT_24, 32), DP_FONT_24, pal->ink, "About");
  }

  int cy = L->narrow ? 54 : 30;
  int st[ABOUT_MAX_LINES], ln[ABOUT_MAX_LINES];
  int group_counter = 0;
  for (int i = 0; i < ABOUT_BLOCK_COUNT; i++) {
    const about_block *b = &ABOUT_BLOCKS[i];
    if (b->kind == BLK_HEADING) {
      cy += (i > 0) ? 30 : 2;
      int n = about_wrap(DP_FONT_16, b->text, L->prose_w, st, ln);
      if (n < 1) n = 1;
      about_draw_wrapped(cb, W, clip_h, L->prose_x, cy + sy_off, L->prose_w, 26, DP_FONT_16, pal->ink, b->text);
      cy += n * 26;
    } else if (b->kind == BLK_PARA) {
      cy += 10;
      int n = about_rich_pass(b->text, L->prose_x, cy, L->prose_w, 24, DP_FONT_15,
                              cb, W, clip_h, sy_off, pal, NULL, &group_counter, 0,
                              ui->focus_link, hov_group, ui->mouse_down, ui->keyed);
      cy += n * 24;
    } else if (b->kind == BLK_STEP) {
      cy += (b->step_num == 1) ? 14 : 12;
      char num[12];
      snprintf(num, sizeof num, "%02d", b->step_num);
      dp_font_draw(cb, W, clip_h, L->prose_x, cy + sy_off + dp_font_line_top(DP_FONT_12_5, 24),
                   DP_FONT_12_5, pal->blue, num);
      int n = about_rich_pass(b->text, L->prose_x + 36, cy, L->prose_w - 36, 24, DP_FONT_15,
                              cb, W, clip_h, sy_off, pal, NULL, &group_counter, 0,
                              ui->focus_link, hov_group, ui->mouse_down, ui->keyed);
      cy += n * 24;
    } else if (b->kind == BLK_BULLET) {
      cy += (i > 0 && ABOUT_BLOCKS[i - 1].kind == BLK_BULLET) ? 12 : 14;
      dp_ui_fill_rect(cb, W, clip_h, L->prose_x + 2, cy + sy_off + 9, 6, 6, pal->sky);
      int n = about_rich_pass(b->text, L->prose_x + 24, cy, L->prose_w - 24, 24, DP_FONT_15,
                              cb, W, clip_h, sy_off, pal, NULL, &group_counter, 0,
                              ui->focus_link, hov_group, ui->mouse_down, ui->keyed);
      cy += n * 24;
    }
  }
}

/* Subtle 4px right-edge scroll thumb matching catalog_ui.c */
static void about_draw_scroll_thumb(
  const dp_about_ui *ui,
  const about_layout *L,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  if (!ui || !L || !pal || !fb) return;
  if (L->max_scroll <= 0 || ui->scroll_thumb_ms == 0u) return;
  int track_y0 = L->prose_band_y + 8;
  int track_y1 = L->prose_band_y + L->prose_band_h - 8;
  int track_h = track_y1 - track_y0;
  if (track_h < 28) return;
  double fade = (ui->motion == DP_MOTION_CALM || ui->scroll_thumb_ms >= 250u)
    ? 1.0
    : ((double)ui->scroll_thumb_ms / 250.0);
  int alpha = (int)floor(135.0 * fade + 0.5);
  if (alpha <= 0) return;
  double content_h = (double)track_h + (double)L->max_scroll;
  int thumb_h = (int)floor((double)track_h * ((double)track_h / content_h) + 0.5);
  if (thumb_h < 24) thumb_h = 24;
  if (thumb_h > track_h) thumb_h = track_h;
  double ratio = (double)about_vis_scroll(ui, L) / (double)L->max_scroll;
  if (ratio < 0.0) ratio = 0.0;
  if (ratio > 1.0) ratio = 1.0;
  int thumb_y = track_y0 + (int)floor((double)(track_h - thumb_h) * ratio + 0.5);
  int track_x = L->narrow ? (L->w - 6) : (L->prose_x + L->prose_w + 8);
  if (track_x > L->w - 6) track_x = L->w - 6;
  dp_ui_blend_rect(fb, L->w, L->h, track_x, thumb_y, 4, thumb_h, about_rgba_alpha(pal->dim, (uint8_t)alpha));
}

static void about_draw_nav(
  dp_about_ui *ui,
  const about_layout *L,
  const dp_theme_palette *pal,
  uint32_t *fb
) {
  int W = L->w, H = L->h;
  if (L->narrow) {
    /* Compact horizontal section strip pinned above prose on phone/narrow windows (w <= 640),
       clipped cleanly to [L->col_x, L->col_x + L->col_w) with smooth edge fades. */
    int sy = L->band_y;
    int sh = L->strip_h;
    int sw = L->col_w;
    int sx0 = L->col_x;
    int draw_h = sh > 2 ? (sh - 2) : sh;
    int max_sx = L->strip_total_w > sw ? (L->strip_total_w - sw) : 0;
    int ssc = ui->strip_scroll;
    if (ssc < 0) ssc = 0;
    if (ssc > max_sx) ssc = max_sx;
    dp_ui_fill_rect(fb, W, H, sx0, sy + sh - 2, sw, 2, pal->line);

    if (sw <= 0 || draw_h <= 0 || sx0 < 0 || sx0 + sw > W || sy < 0 || sy + draw_h > H) return;
    if (dp_canvas_on(fb)) {
      int pill_h = 26;
      int pill_y = (draw_h - pill_h) / 2;
      int fade_w = sw / 6;
      if (fade_w > 22) fade_w = 22;
      int fade_l = (ssc > 0) ? fade_w : 0;
      int fade_r = (ssc < max_sx) ? fade_w : 0;
      int kept = dp_canvas_keep(fb, sx0, sy, sw, draw_h);
      dp_canvas_clip(fb, sx0, sy, sw, draw_h);
      for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
        int lx = L->strip_x[i] - ssc;
        int pw = L->strip_w[i];
        if (lx + pw <= 0 || lx >= sw) continue;
        int active = (i == ui->active_sec);
        int hov = !ui->strip_drag_moved &&
                  pt_in(ui->hover_x, ui->hover_y, sx0 + lx, sy + pill_y, pw, pill_h) &&
                  ui->hover_x >= sx0 && ui->hover_x < sx0 + sw;
        int pdy = (hov && ui->mouse_down) ? 1 : 0;
        if (active) {
          dp_ui_draw_notched_box(fb, W, H, sx0 + lx + 2, sy + pill_y + pdy + 2, pw - 4, pill_h - 4,
                                 pal->hover, pal->line, 2);
        } else if (hov) {
          dp_ui_fill_rect(fb, W, H, sx0 + lx + 2, sy + pill_y + pdy + 2, pw - 4, pill_h - 4, pal->hover);
        }
        dp_font_draw(fb, W, H, sx0 + lx + 9, sy + pill_y + pdy + dp_font_line_top(DP_FONT_13_5, pill_h),
                     DP_FONT_13_5, (active || hov) ? pal->ink : pal->dim, ABOUT_SEC_LABELS[i]);
        if (active && ui->keyed && ui->focus_link < 0 && !ui->focus_back) {
          dp_ui_draw_outline(fb, W, H, sx0 + lx + 2, sy + pill_y + pdy + 2, pw - 4, pill_h - 4,
                             DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
        }
      }
      dp_canvas_unclip(fb);
      if (kept) {
        for (int x = 0; x < fade_l; x++) {
          int a = (x * 255) / fade_l;
          if (a < 255) dp_canvas_mix(fb, sx0 + x, sy, 1, draw_h, 255 - a);
        }
        for (int x = sw - fade_r; x < sw; x++) {
          int a = ((sw - 1 - x) * 255) / fade_r;
          if (a < 255) dp_canvas_mix(fb, sx0 + x, sy, 1, draw_h, 255 - a);
        }
        dp_canvas_drop(fb);
      }
      return;
    }
    int need = sw * draw_h;
    if (ui->strip_cap < need) {
      uint32_t *sp = (uint32_t *)realloc(ui->strip_pixels, (size_t)need * sizeof(uint32_t));
      if (!sp) return;
      ui->strip_pixels = sp;
      ui->strip_cap = need;
    }
    uint32_t *sb = ui->strip_pixels;
    for (int y = 0; y < draw_h; y++) {
      memcpy(sb + (size_t)y * (size_t)sw, fb + (size_t)(sy + y) * (size_t)W + (size_t)sx0, (size_t)sw * sizeof(uint32_t));
    }

    int pill_h = 26;
    int pill_y = (draw_h - pill_h) / 2;
    for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
      int lx = L->strip_x[i] - ssc;
      int pw = L->strip_w[i];
      if (lx + pw <= 0 || lx >= sw) continue;
      int active = (i == ui->active_sec);
      int hov = !ui->strip_drag_moved &&
                pt_in(ui->hover_x, ui->hover_y, sx0 + lx, sy + pill_y, pw, pill_h) &&
                ui->hover_x >= sx0 && ui->hover_x < sx0 + sw;
      int pdy = (hov && ui->mouse_down) ? 1 : 0;
      if (active) {
        dp_ui_draw_notched_box(sb, sw, draw_h, lx + 2, pill_y + pdy + 2, pw - 4, pill_h - 4,
                               pal->hover, pal->line, 2);
      } else if (hov) {
        dp_ui_fill_rect(sb, sw, draw_h, lx + 2, pill_y + pdy + 2, pw - 4, pill_h - 4, pal->hover);
      }
      dp_font_draw(sb, sw, draw_h, lx + 9, pill_y + pdy + dp_font_line_top(DP_FONT_13_5, pill_h),
                   DP_FONT_13_5, (active || hov) ? pal->ink : pal->dim, ABOUT_SEC_LABELS[i]);
      if (active && ui->keyed && ui->focus_link < 0 && !ui->focus_back) {
        dp_ui_draw_outline(sb, sw, draw_h, lx + 2, pill_y + pdy + 2, pw - 4, pill_h - 4,
                           DP_TOK_FOCUS_OFFSET_TIGHT, DP_TOK_FOCUS_THICK, pal->focus);
      }
    }

    int fade_w = sw / 6;
    if (fade_w > 22) fade_w = 22;
    int fade_l = (ssc > 0) ? fade_w : 0;
    int fade_r = (ssc < max_sx) ? fade_w : 0;
    for (int y = 0; y < draw_h; y++) {
      uint32_t *dst = fb + (size_t)(sy + y) * (size_t)W + (size_t)sx0;
      const uint32_t *src = sb + (size_t)y * (size_t)sw;
      for (int x = 0; x < sw; x++) {
        uint32_t fg = src[x];
        uint32_t bg = dst[x];
        if (fg == bg) continue;
        uint8_t a = 255u;
        if (fade_l > 0 && x < fade_l) {
          a = (uint8_t)((x * 255) / fade_l);
        } else if (fade_r > 0 && x >= sw - fade_r) {
          a = (uint8_t)(((sw - 1 - x) * 255) / fade_r);
        }
        dst[x] = (a == 255u) ? fg : about_blend_rgb(bg, fg, a);
      }
    }
    return;
  }

  dp_ui_fill_rect(fb, W, H, L->div_x, L->band_y + 12, 2, L->band_h - 24, pal->line);
  uint32_t *nb = fb + (size_t)L->band_y * (size_t)W;
  int NH = L->band_h;
  if (L->band_y + NH > H) NH = H - L->band_y;
  int nsc = ui->nav_scroll;
  if (nsc < 0) nsc = 0;
  if (nsc > L->nav_max_scroll) nsc = L->nav_max_scroll;
  int ty = (L->title_y - L->band_y) - nsc;
  dp_font_draw(nb, W, NH, L->nav_x + 8, ty + dp_font_line_top(DP_FONT_22, 28), DP_FONT_22, pal->ink, "About");
  for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
    int ny = (L->nav_y[i] - L->band_y) - nsc;
    int screen_ny = L->band_y + ny;
    int active = (i == ui->active_sec);
    int hov = (ui->hover_y >= L->band_y && ui->hover_y < L->band_y + NH) &&
              pt_in(ui->hover_x, ui->hover_y, L->nav_x, screen_ny, L->nav_w, L->nav_h);
    if (active) {
      dp_ui_draw_notched_box(nb, W, NH, L->nav_x + 2, ny + 2, L->nav_w - 4, L->nav_h - 4,
                             pal->hover, pal->line, 2);
    } else if (hov) {
      dp_ui_fill_rect(nb, W, NH, L->nav_x + 2, ny + 2, L->nav_w - 4, L->nav_h - 4, pal->hover);
    }
    dp_font_draw(nb, W, NH, L->nav_x + 12, ny + dp_font_line_top(DP_FONT_13_5, L->nav_h),
                 DP_FONT_13_5, (active || hov) ? pal->ink : pal->dim, ABOUT_SEC_LABELS[i]);
    if (active && ui->keyed && ui->focus_link < 0 && !ui->focus_back) {
      dp_ui_draw_outline(nb, W, NH, L->nav_x + 2, ny + 2, L->nav_w - 4, L->nav_h - 4,
                         DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
    }
  }
}

static void about_draw_back(const dp_about_ui *ui, const about_layout *L, const dp_theme_palette *pal, uint32_t *fb) {
  int back_hov = pt_in(ui->hover_x, ui->hover_y, L->back_x, L->corner_y, L->back_w, L->corner_h);
  int bdy = (back_hov && ui->mouse_down) ? 2 : 0;
  dp_ui_draw_corner_for(fb, L->w, L->h, L->back_x, L->corner_y + bdy, L->back_w, L->corner_h,
                        DP_HINT_BACK, ui->input_mode, DP_ICON_BACK, pal->ink, back_hov, pal->line, pal);
  if (ui->keyed && ui->focus_back) {
    dp_ui_draw_outline(fb, L->w, L->h, L->back_x + 2, L->corner_y + bdy + 2, L->back_w - 4, L->corner_h - 4,
                       DP_TOK_FOCUS_OFFSET, DP_TOK_FOCUS_THICK, pal->focus);
  }
}

static void about_draw_bars(
  const dp_about_ui *ui,
  const about_layout *L,
  const dp_theme_palette *pal,
  uint32_t *fb,
  int draw_back
) {
  int W = L->w, H = L->h;
  dp_mark_draw(fb, W, H, DP_TOK_BAR_MARK_X, (L->top_h - DP_TOK_BAR_MARK_PX) / 2, DP_TOK_BAR_MARK_PX, ui->logo_pose, ui->logo_colour, ui->theme_mode, 1);
  dp_ui_status_box st = L->status;
  int snd_hov = pt_in(ui->hover_x, ui->hover_y, st.x, st.y, st.w, st.h);
  if (snd_hov && ui->mouse_down) st.y += 2;
  dp_ui_draw_status_for(fb, W, H, &st, L->top_h, ui->menu_sounds, snd_hov, ui->input_mode, pal);
  if (draw_back) about_draw_back(ui, L, pal, fb);
}

void dp_about_ui_init(dp_about_ui *ui) {
  if (!ui) return;
  memset(ui, 0, sizeof *ui);
  ui->pending_jump_sec = -1;
  ui->focus_link = -1;
  ui->last_sound = -1;
  ui->hover_x = -1;
  ui->hover_y = -1;
  ui->prev_hover_x = -1;
  ui->prev_hover_y = -1;
  ui->theme_pref = DP_THEME_SYSTEM;
  ui->theme_mode = DP_THEME_MODE_LIGHT;
}

void dp_about_ui_free(dp_about_ui *ui) {
  if (!ui) return;
  dp_canvas_close(ui->dyn_pixels);
  dp_canvas_close(ui->pixels);
  dp_ui_underlay_free(&ui->under_pics);
  free(ui->dyn_pixels);
  ui->dyn_pixels = NULL;
  ui->dyn_cap = 0;
  free(ui->strip_pixels);
  ui->strip_pixels = NULL;
  ui->strip_cap = 0;
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  free(ui->underlay_pixels);
  ui->underlay_pixels = NULL;
  ui->underlay_w = ui->underlay_h = 0;
  free(ui->base_pixels);
  ui->base_pixels = NULL;
  ui->base_cap = 0;
  free(ui->layer_pixels);
  ui->layer_pixels = NULL;
  ui->layer_cap = 0;
  dp_ui_bg_cache_free(&ui->bg_cache);
  dp_ui_fade_buf_free(&ui->fade_buf);
}

void dp_about_ui_set_viewport(dp_about_ui *ui, int w, int h) {
  if (!ui) return;
  if (w < 320) w = 320;
  if (h < 240) h = 240;
  ui->vp_w = w;
  ui->vp_h = h;
}

void dp_about_ui_set_theme(dp_about_ui *ui, dp_theme_pref pref, dp_theme_mode mode) {
  if (!ui) return;
  ui->theme_pref = pref;
  ui->theme_mode = mode;
}

void dp_about_ui_set_input_mode(dp_about_ui *ui, dp_ui_input_mode mode) {
  if (!ui) return;
  ui->input_mode = mode;
}

void dp_about_ui_set_keyed(dp_about_ui *ui, int keyed) {
  if (!ui) return;
  ui->keyed = keyed ? 1 : 0;
}

void dp_about_ui_set_motion(dp_about_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  ui->motion = motion;
  if (motion == DP_MOTION_CALM) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
}

int dp_about_ui_last_sound(const dp_about_ui *ui) {
  return ui ? ui->last_sound : -1;
}

void dp_about_ui_set_bar(
  dp_about_ui *ui,
  dp_logo_pose pose,
  dp_logo_colour colour,
  int menu_sounds,
  int pad_connected
) {
  if (!ui) return;
  ui->logo_pose = pose;
  ui->logo_colour = colour;
  ui->menu_sounds = menu_sounds ? 1 : 0;
  ui->pad_connected = pad_connected ? 1 : 0;
}

void dp_about_ui_jump_section(dp_about_ui *ui, dp_about_section sec) {
  if (!ui) return;
  int idx = (int)sec;
  if (idx < 0) idx = 0;
  if (idx >= DP_ABOUT_SEC_COUNT) idx = DP_ABOUT_SEC_COUNT - 1;
  ui->active_sec = idx;
  ui->focus_link = -1;
  ui->focus_back = 0;
  ui->pending_jump_sec = idx;
}

void dp_about_ui_set_mouse_down(dp_about_ui *ui, int mouse_down) {
  if (!ui) return;
  int next = mouse_down ? 1 : 0;
  if (next != ui->mouse_down) ui->hover_anim_ms = 200u;
  ui->mouse_down = next;
}

void dp_about_ui_begin_open(
  dp_about_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
) {
  if (!ui) return;
  ui->motion = motion;
  ui->anim_motion = motion;
  ui->view_phase = 1;
  ui->view_ms = 0u;
  ui->open_ms = 0u;
  if (underlay && w > 0 && h > 0) {
    size_t n = (size_t)w * (size_t)h;
    dp_canvas_settle(underlay);
    dp_ui_underlay_changed(&ui->under_pics);
    uint32_t *cp = (uint32_t *)realloc(ui->underlay_pixels, n * sizeof(uint32_t));
    if (cp) {
      memcpy(cp, underlay, n * sizeof(uint32_t));
      ui->underlay_pixels = cp;
      ui->underlay_w = w;
      ui->underlay_h = h;
    }
  }
}

void dp_about_ui_set_bare_underlay(dp_about_ui *ui, const uint32_t *bare, int w, int h) {
  if (!ui) return;
  if (bare) dp_canvas_settle(bare);
  dp_ui_underlay_changed(&ui->under_pics);
  free(ui->bare_pixels);
  ui->bare_pixels = NULL;
  if (!bare || w <= 0 || h <= 0 || w != ui->underlay_w || h != ui->underlay_h) return;
  size_t n = (size_t)w * (size_t)h;
  ui->bare_pixels = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (ui->bare_pixels) memcpy(ui->bare_pixels, bare, n * sizeof(uint32_t));
}

void dp_about_ui_begin_close(dp_about_ui *ui, dp_motion_pref motion) {
  if (!ui) return;
  if (ui->view_phase == 2 || ui->view_phase == 3) return;
  ui->motion = motion;
  ui->anim_motion = motion;
  ui->labels_from = (ui->view_phase == 1) ? dp_ui_labels_open_level(ui->view_ms) : 0.0;
  ui->open_ms = (ui->view_phase == 1) ? ui->view_ms : VIEW_OPEN_ALL_MS;
  ui->view_phase = 2;
  ui->view_ms = 0u;
}

void dp_about_ui_tick(dp_about_ui *ui, uint32_t dt_ms) {
  if (!ui) return;
  ui->scroll_ticked = 1;
  (void)dp_ui_smooth_scroll_step(&ui->scroll_vis, (double)ui->scroll_px, dt_ms, ui->motion == DP_MOTION_CALM);
  if (ui->scroll_thumb_ms > 0u) {
    ui->scroll_thumb_ms = (dt_ms >= ui->scroll_thumb_ms) ? 0u : (ui->scroll_thumb_ms - dt_ms);
  }
  if (ui->hover_anim_ms > 0u) {
    ui->hover_anim_ms = (dt_ms >= ui->hover_anim_ms) ? 0u : (ui->hover_anim_ms - dt_ms);
  }
  if (ui->view_phase == 0) {
    if (ui->layer_pixels) {
      free(ui->layer_pixels);
      ui->layer_pixels = NULL;
      ui->layer_cap = 0;
    }
    if (ui->base_pixels) {
      free(ui->base_pixels);
      ui->base_pixels = NULL;
      ui->base_cap = 0;
    }
    return;
  }
  if (ui->view_phase == 3) return;
  ui->view_ms += dt_ms;
  int calm = (ui->anim_motion == DP_MOTION_CALM);
  if (ui->view_phase == 1 && ui->view_ms >= dp_ui_view_parts_in_ms(3, ui->anim_motion, 0)) {
    ui->view_phase = 0;
    free(ui->layer_pixels);
    ui->layer_pixels = NULL;
    ui->layer_cap = 0;
    free(ui->base_pixels);
    ui->base_pixels = NULL;
    ui->base_cap = 0;
  } else if (ui->view_phase == 2 && ui->view_ms >= (calm ? VIEW_CALM_OUT_MS : VIEW_PART_OUT_MS)) {
    ui->view_phase = 3;
  }
}

int dp_about_ui_close_done(const dp_about_ui *ui) {
  return ui && ui->view_phase == 3;
}

int dp_about_ui_is_animating(const dp_about_ui *ui) {
  if (!ui) return 0;
  if (ui->view_phase == 1 || ui->view_phase == 2) return 1;
  if (ui->scroll_thumb_ms > 0u) return 1;
  if (ui->hover_anim_ms > 0u) return 1;
  if (ui->motion != DP_MOTION_CALM && ui->scroll_ticked &&
      fabs(ui->scroll_vis - (double)ui->scroll_px) > 0.5) {
    return 1;
  }
  return 0;
}

static int about_scroll_by(dp_about_ui *ui, int dy, int immediate) {
  if (!ui || dy == 0) return 0;
  about_layout L;
  about_compute(ui, &L);
  ui->max_scroll = L.max_scroll;
  about_sync_scroll_vis(ui, &L);

  /* When hovering the narrow horizontal pill strip, wheel scrolls strip_scroll horizontally */
  if (L.narrow && L.strip_total_w > L.col_w &&
      ui->hover_x >= L.col_x && ui->hover_x < L.col_x + L.col_w &&
      ui->hover_y >= L.band_y && ui->hover_y < L.band_y + L.strip_h) {
    int max_sx = L.strip_total_w - L.col_w;
    int snext = ui->strip_scroll + dy;
    if (snext < 0) snext = 0;
    if (snext > max_sx) snext = max_sx;
    if (snext != ui->strip_scroll) {
      ui->strip_scroll = snext;
      return 1;
    }
    return 0;
  }

  /* When hovering the nav rail on short windows, wheel-scroll nav_scroll first */
  if (!L.narrow && L.nav_max_scroll > 0 &&
      ui->hover_x >= L.nav_x && ui->hover_x < L.div_x &&
      ui->hover_y >= L.band_y && ui->hover_y < L.band_y + L.band_h) {
    int nnext = ui->nav_scroll + dy;
    if (nnext < 0) nnext = 0;
    if (nnext > L.nav_max_scroll) nnext = L.nav_max_scroll;
    if (nnext != ui->nav_scroll) {
      ui->nav_scroll = nnext;
      return 1;
    }
  }

  int next = ui->scroll_px + dy;
  if (next < 0) next = 0;
  if (next > L.max_scroll) next = L.max_scroll;
  if (next == ui->scroll_px) return 0;
  int prev_sec = ui->active_sec;
  about_set_scroll_target(ui, &L, next);
  if (immediate) {
    ui->scroll_vis = (double)ui->scroll_px;
    ui->last_scroll_target = ui->scroll_px;
  }
  about_sync_active_from_scroll(ui, &L);
  if (ui->active_sec != prev_sec) about_ensure_strip_visible(ui, &L);
  return 1;
}

int dp_about_ui_scroll_pixels(dp_about_ui *ui, int dy) {
  return about_scroll_by(ui, dy, 1);
}

int dp_about_ui_scroll_wheel(dp_about_ui *ui, int wheel_y) {
  if (!ui || wheel_y == 0) return 0;
  return about_scroll_by(ui, wheel_y > 0 ? -ABOUT_WHEEL_STEP : ABOUT_WHEEL_STEP, 0);
}

int dp_about_ui_scroll_wheel_x(dp_about_ui *ui, float wheel_x_px) {
  if (!ui || wheel_x_px == 0.0f) return 0;
  about_layout L;
  about_compute(ui, &L);
  if (!L.narrow) return 0;
  int max_sx = L.strip_total_w > L.col_w ? (L.strip_total_w - L.col_w) : 0;
  if (max_sx <= 0) return 0;
  int dx = (int)floor((double)wheel_x_px + 0.5);
  if (dx == 0) dx = (wheel_x_px > 0.0f) ? 1 : -1;
  int next = ui->strip_scroll + dx;
  if (next < 0) next = 0;
  if (next > max_sx) next = max_sx;
  if (next == ui->strip_scroll) return 0;
  ui->strip_scroll = next;
  return 1;
}

void dp_about_ui_render(dp_about_ui *ui, dp_frame *out_frame) {
  if (!ui) return;
  about_layout L;
  about_compute(ui, &L);
  if (ui->pending_jump_sec >= 0 && ui->pending_jump_sec < DP_ABOUT_SEC_COUNT) {
    about_set_scroll_target(ui, &L, L.sec_y[ui->pending_jump_sec]);
    ui->active_sec = ui->pending_jump_sec;
    ui->pending_jump_sec = -1;
    about_ensure_strip_visible(ui, &L);
  }
  ui->max_scroll = L.max_scroll;
  about_sync_scroll_vis(ui, &L);
  if (L.narrow) {
    int max_sx = L.strip_total_w > L.col_w ? (L.strip_total_w - L.col_w) : 0;
    if (ui->strip_scroll < 0) ui->strip_scroll = 0;
    if (ui->strip_scroll > max_sx) ui->strip_scroll = max_sx;
  }
  int vis_scroll = about_vis_scroll(ui, &L);
  int fade_top = (vis_scroll > 0) ? DP_TOK_FADE_PROSE_TOP_PX : 0;
  int fade_bot = (L.max_scroll > 0 && vis_scroll < L.max_scroll) ? DP_TOK_FADE_PROSE_BOT_PX : 0;

  uint32_t *fb = about_fb(ui, L.w, L.h);
  (void)dp_canvas_begin(fb, L.w, L.h);
  const dp_theme_palette *pal = dp_theme_palette_for(ui->theme_mode);
  dp_ui_draw_page_bg(fb, L.w, L.h, pal, ui->theme_mode, &ui->bg_cache);

  int animating = (ui->view_phase == 1 || ui->view_phase == 2 || ui->view_phase == 3);
  if (!animating) {
    about_draw_nav(ui, &L, pal, fb);
    if (fade_top > 0 || fade_bot > 0) {
      dp_ui_fade_capture(&ui->fade_buf, fb, L.w, L.h, L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                         fade_top, fade_bot);
    }
    about_draw_prose(ui, &L, pal, fb);
    if (fade_top > 0 || fade_bot > 0) {
      dp_ui_fade_apply(&ui->fade_buf, fb, L.w, L.h, L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                       fade_top, fade_bot);
    }
    about_draw_scroll_thumb(ui, &L, pal, fb);
    about_draw_bars(ui, &L, pal, fb, 1);
  } else {
    int calm = (ui->anim_motion == DP_MOTION_CALM);
    int need = L.w * L.h;
    int listed = dp_canvas_on(fb);
    if (!listed && ui->layer_cap < need) {
      uint32_t *lp = (uint32_t *)realloc(ui->layer_pixels, (size_t)need * sizeof(uint32_t));
      if (lp) { ui->layer_pixels = lp; ui->layer_cap = need; }
    }
    if (ui->underlay_pixels && ui->underlay_w == L.w && ui->underlay_h == L.h) {
      double m_alpha = 0.0;
      if (ui->view_phase == 1) {
        double p = calm ? (double)ui->view_ms / (double)VIEW_CALM_IN_MS
                        : (double)ui->view_ms / (double)VIEW_MENU_FADE_MS;
        if (p > 1.0) p = 1.0;
        m_alpha = 1.0 - p;
      } else {
        double p = calm ? (double)ui->view_ms / (double)VIEW_CALM_OUT_MS
                        : (double)ui->view_ms / (double)VIEW_PART_OUT_MS;
        if (p > 1.0) p = 1.0;
        m_alpha = p;
      }
      /* the labels behind the menu go over 0.3 s and come back once the menu does, as the site's .labels do */
      double labels = ui->view_phase == 1 ? dp_ui_labels_open_level(ui->view_ms)
        : dp_ui_labels_close_level(ui->view_ms, ui->anim_motion, ui->labels_from);
      if (listed) {
        dp_ui_underlay_draw(&ui->under_pics, fb, L.w, L.h, ui->underlay_pixels, ui->bare_pixels, 0, 0, 0,
                            (int)(m_alpha * 255.0 + 0.5), (int)(labels * 255.0 + 0.5));
      } else {
        dp_ui_view_underlay_mix(fb, ui->underlay_pixels, ui->bare_pixels, (size_t)need, m_alpha, labels);
      }
    }
    /* its parts come in one after another, as the site's viewIn() brings .about-nav, .about-text and .view-bar,
       and leave together; the logo and the sound's button stay where they stand */
    if (listed) {
      if (ui->view_phase != 3) {
        for (int part = 0; part < 3; part++) {
          int dy = 0;
          double alpha = 1.0;
          dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, 0, part, L.w, L.h, &dy, &alpha);
          if (alpha <= 0.004) continue;
          int op = (int)(alpha * 255.0 + 0.5);
          if (op > 255) op = 255;
          (void)dp_canvas_group_begin(fb);
          if (part == 0) {
            about_draw_nav(ui, &L, pal, fb);
          } else if (part == 1) {
            if (fade_top > 0 || fade_bot > 0) {
              dp_ui_fade_capture(&ui->fade_buf, fb, L.w, L.h,
                                 L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                                 fade_top, fade_bot);
            }
            about_draw_prose(ui, &L, pal, fb);
            if (fade_top > 0 || fade_bot > 0) {
              dp_ui_fade_apply(&ui->fade_buf, fb, L.w, L.h,
                               L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                               fade_top, fade_bot);
            }
          } else {
            about_draw_back(ui, &L, pal, fb);
          }
          dp_canvas_group_put(fb, 0, 0, L.w, L.h, 0, dy, op);
          dp_canvas_group_end(fb);
        }
      }
    } else {
      if (ui->base_cap < need) {
        uint32_t *bp = (uint32_t *)realloc(ui->base_pixels, (size_t)need * sizeof(uint32_t));
        if (bp) { ui->base_pixels = bp; ui->base_cap = need; }
      }
      if (ui->layer_pixels && ui->base_pixels && ui->base_cap >= need && ui->view_phase != 3) {
        memcpy(ui->base_pixels, fb, (size_t)need * sizeof(uint32_t));
        for (int part = 0; part < 3; part++) {
          int dy = 0;
          double alpha = 1.0;
          dp_ui_view_part_pose(ui->view_phase, ui->view_ms, ui->open_ms, ui->anim_motion, 0, part, L.w, L.h, &dy, &alpha);
          if (alpha <= 0.004) continue;
          memcpy(ui->layer_pixels, ui->base_pixels, (size_t)need * sizeof(uint32_t));
          if (part == 0) {
            about_draw_nav(ui, &L, pal, ui->layer_pixels);
          } else if (part == 1) {
            if (fade_top > 0 || fade_bot > 0) {
              dp_ui_fade_capture(&ui->fade_buf, ui->layer_pixels, L.w, L.h,
                                 L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                                 fade_top, fade_bot);
            }
            about_draw_prose(ui, &L, pal, ui->layer_pixels);
            if (fade_top > 0 || fade_bot > 0) {
              dp_ui_fade_apply(&ui->fade_buf, ui->layer_pixels, L.w, L.h,
                               L.prose_x - 4, L.prose_band_y, L.prose_w + 8, L.prose_band_h,
                               fade_top, fade_bot);
            }
          } else {
            about_draw_back(ui, &L, pal, ui->layer_pixels);
          }
          dp_ui_view_part_over(fb, ui->layer_pixels, ui->base_pixels, L.w, L.h, 0, L.h, dy, alpha);
        }
      }
    }
    about_draw_bars(ui, &L, pal, fb, 0);
  }

  if (out_frame) {
    out_frame->pixels = fb;
    out_frame->width = L.w;
    out_frame->height = L.h;
    out_frame->stride_pixels = L.w;
  }
}

static void about_ensure_nav_visible(dp_about_ui *ui, const about_layout *L) {
  if (!ui || !L) return;
  if (L->narrow) {
    ui->nav_scroll = 0;
    about_ensure_strip_visible(ui, L);
    return;
  }
  if (L->nav_max_scroll <= 0) {
    ui->nav_scroll = 0;
    return;
  }
  int y0 = L->nav_y[ui->active_sec] - L->band_y;
  int y1 = y0 + L->nav_h;
  if (y0 - ui->nav_scroll < 12) ui->nav_scroll = y0 - 12;
  if (y1 - ui->nav_scroll > L->band_h - 12) ui->nav_scroll = y1 - (L->band_h - 12);
  if (ui->nav_scroll < 0) ui->nav_scroll = 0;
  if (ui->nav_scroll > L->nav_max_scroll) ui->nav_scroll = L->nav_max_scroll;
}

static void about_scroll_link_into_view(dp_about_ui *ui, const about_layout *L, int group) {
  for (int i = 0; i < L->link_count; i++) {
    if (L->links[i].group != group) continue;
    int ly = L->links[i].y;
    int target = ui->scroll_px;
    if (ly - target < 40) target = ly - 40;
    if (ly + L->links[i].h - target > L->prose_band_h - 48) {
      target = ly + L->links[i].h - (L->prose_band_h - 48);
    }
    about_set_scroll_target(ui, L, target);
    about_sync_active_from_scroll(ui, L);
    about_ensure_nav_visible(ui, L);
    break;
  }
}

static int about_find_section_link(const dp_about_ui *ui, const about_layout *L) {
  if (!ui || !L || L->link_count <= 0) return -1;
  int y0 = L->sec_y[ui->active_sec];
  int y1 = (ui->active_sec + 1 < DP_ABOUT_SEC_COUNT) ? L->sec_y[ui->active_sec + 1] : L->content_h;
  /* Prefer a visible link in the active section */
  for (int i = 0; i < L->link_count; i++) {
    int ly = L->links[i].y;
    if (ly >= y0 && ly < y1 && ly + L->links[i].h > ui->scroll_px && ly < ui->scroll_px + L->prose_band_h) {
      return L->links[i].group;
    }
  }
  /* Next, any link currently visible inside the prose viewport */
  for (int i = 0; i < L->link_count; i++) {
    int ly = L->links[i].y;
    if (ly + L->links[i].h > ui->scroll_px && ly < ui->scroll_px + L->prose_band_h) {
      return L->links[i].group;
    }
  }
  /* Finally, any link inside the active section */
  for (int i = 0; i < L->link_count; i++) {
    int ly = L->links[i].y;
    if (ly >= y0 && ly < y1) return L->links[i].group;
  }
  return -1;
}

static int about_activate_link(dp_about_ui *ui, const about_link_hit *hit) {
  if (!ui || !hit || !hit->url || hit->url_len <= 0) return DP_ABOUT_ACT_NONE;
  if (hit->url_len == 8 && strncmp(hit->url, "profile:", 8) == 0) {
    ui->last_sound = DP_UI_SND_OPEN;
    return DP_ABOUT_ACT_OPEN_PROFILE;
  }
  int n = hit->url_len;
  if (n >= (int)sizeof(ui->open_url)) n = (int)sizeof(ui->open_url) - 1;
  memcpy(ui->open_url, hit->url, (size_t)n);
  ui->open_url[n] = '\0';
  ui->last_sound = DP_UI_SND_OPEN;
  return DP_ABOUT_ACT_OPEN_URL;
}

int dp_about_ui_step_input(
  dp_about_ui *ui,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
) {
  if (!ui) return DP_ABOUT_ACT_NONE;
  ui->last_sound = -1;
  if (ui->view_phase == 2 || ui->view_phase == 3) return DP_ABOUT_ACT_NONE;
  if (mouse_x >= 0 && mouse_y >= 0 &&
      (mouse_x != ui->prev_hover_x || mouse_y != ui->prev_hover_y || mouse_clicked)) {
    ui->hover_x = mouse_x;
    ui->hover_y = mouse_y;
    ui->prev_hover_x = mouse_x;
    ui->prev_hover_y = mouse_y;
    ui->hover_anim_ms = 200u;
  }
  if (ui_keys != 0u) ui->keyed = 1;
  else if (mouse_clicked) ui->keyed = 0;

  about_layout L;
  about_compute(ui, &L);
  ui->max_scroll = L.max_scroll;
  about_sync_scroll_vis(ui, &L);

  /* Touch/mouse horizontal drag on the narrow section strip */
  int suppress_strip_click = 0;
  if (L.narrow) {
    int max_sx = L.strip_total_w > L.col_w ? (L.strip_total_w - L.col_w) : 0;
    if (ui->mouse_down && mouse_x >= 0 && mouse_y >= 0) {
      if (!ui->strip_dragging) {
        if (max_sx > 0 && mouse_y >= L.band_y && mouse_y < L.band_y + L.strip_h &&
            mouse_x >= L.col_x && mouse_x < L.col_x + L.col_w) {
          ui->strip_dragging = 1;
          ui->strip_drag_moved = 0;
          ui->strip_drag_start_x = mouse_x;
          ui->strip_drag_start_scroll = ui->strip_scroll;
        }
      } else {
        int dx = mouse_x - ui->strip_drag_start_x;
        if (!ui->strip_drag_moved && (dx >= 6 || dx <= -6)) {
          ui->strip_drag_moved = 1;
        }
        if (ui->strip_drag_moved) {
          int next_sx = ui->strip_drag_start_scroll - dx;
          if (next_sx < 0) next_sx = 0;
          if (next_sx > max_sx) next_sx = max_sx;
          ui->strip_scroll = next_sx;
        }
      }
    } else if (ui->strip_dragging) {
      suppress_strip_click = ui->strip_drag_moved;
      ui->strip_dragging = 0;
      ui->strip_drag_moved = 0;
    }
  } else {
    ui->strip_dragging = 0;
    ui->strip_drag_moved = 0;
  }

  if (ui_keys & DP_UI_THEME) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_ABOUT_ACT_THEME;
  }
  if (ui_keys & DP_UI_SOUND) {
    ui->last_sound = DP_UI_SND_TICK;
    return DP_ABOUT_ACT_TOGGLE_SOUND;
  }
  if (ui_keys & DP_UI_BACK) {
    if (ui->focus_link >= 0 && ui->input_mode == DP_UI_INPUT_PAD) {
      ui->focus_link = -1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_ABOUT_ACT_NONE;
    }
    ui->last_sound = DP_UI_SND_CLOSE;
    return DP_ABOUT_ACT_BACK;
  }

  if (mouse_clicked) {
    if (pt_in(mouse_x, mouse_y, L.status.x, L.status.y, L.status.w, L.status.h)) {
      ui->last_sound = DP_UI_SND_TICK;
      return DP_ABOUT_ACT_TOGGLE_SOUND;
    }
    if (pt_in(mouse_x, mouse_y, L.back_x, L.corner_y, L.back_w, L.corner_h)) {
      ui->focus_back = 1;
      ui->focus_link = -1;
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_ABOUT_ACT_BACK;
    }
    if (L.narrow && !suppress_strip_click && mouse_y >= L.band_y && mouse_y < L.band_y + L.strip_h &&
        mouse_x >= L.col_x && mouse_x < L.col_x + L.col_w) {
      int max_sx = L.strip_total_w > L.col_w ? (L.strip_total_w - L.col_w) : 0;
      int ssc = ui->strip_scroll;
      if (ssc < 0) ssc = 0;
      if (ssc > max_sx) ssc = max_sx;
      for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
        int px = L.col_x + L.strip_x[i] - ssc;
        if (mouse_x >= px && mouse_x < px + L.strip_w[i]) {
          ui->active_sec = i;
          ui->focus_link = -1;
          ui->focus_back = 0;
          about_set_scroll_target(ui, &L, L.sec_y[i]);
          about_ensure_nav_visible(ui, &L);
          ui->last_sound = DP_UI_SND_MOVE;
          return DP_ABOUT_ACT_NONE;
        }
      }
    }
    if (!L.narrow && mouse_y >= L.band_y && mouse_y < L.band_y + L.band_h) {
      for (int i = 0; i < DP_ABOUT_SEC_COUNT; i++) {
        int ny = L.nav_y[i] - ui->nav_scroll;
        if (pt_in(mouse_x, mouse_y, L.nav_x, ny, L.nav_w, L.nav_h)) {
          ui->active_sec = i;
          ui->focus_link = -1;
          ui->focus_back = 0;
          about_set_scroll_target(ui, &L, L.sec_y[i]);
          about_ensure_nav_visible(ui, &L);
          ui->last_sound = DP_UI_SND_MOVE;
          return DP_ABOUT_ACT_NONE;
        }
      }
    }
    if (mouse_y >= L.prose_band_y && mouse_y < L.prose_band_y + L.prose_band_h) {
      int doc_y = (mouse_y - L.prose_band_y) + about_vis_scroll(ui, &L);
      for (int i = 0; i < L.link_count; i++) {
        if (pt_in(mouse_x, doc_y, L.links[i].x, L.links[i].y, L.links[i].w, L.links[i].h)) {
          ui->focus_back = 0;
          return about_activate_link(ui, &L.links[i]);
        }
      }
    }
  }

  if (ui_keys & DP_UI_PAGE_PREV) {
    int step = L.prose_band_h > 96 ? (L.prose_band_h - 48) : 48;
    int next = ui->scroll_px - step;
    if (next < 0) next = 0;
    if (next != ui->scroll_px) {
      about_set_scroll_target(ui, &L, next);
      about_sync_active_from_scroll(ui, &L);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_ABOUT_ACT_NONE;
  }
  if (ui_keys & DP_UI_PAGE_NEXT) {
    int step = L.prose_band_h > 96 ? (L.prose_band_h - 48) : 48;
    int next = ui->scroll_px + step;
    if (next > L.max_scroll) next = L.max_scroll;
    if (next != ui->scroll_px) {
      about_set_scroll_target(ui, &L, next);
      about_sync_active_from_scroll(ui, &L);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_ABOUT_ACT_NONE;
  }

  if (ui_keys & DP_UI_NEXT_PANE) {
    if (ui->focus_back) {
      ui->focus_back = 0;
      ui->focus_link = -1;
    } else if (ui->focus_link < 0) {
      if (L.link_groups > 0) {
        ui->focus_link = 0;
        about_scroll_link_into_view(ui, &L, ui->focus_link);
      } else {
        ui->focus_back = 1;
      }
    } else if (ui->focus_link + 1 < L.link_groups) {
      ui->focus_link++;
      about_scroll_link_into_view(ui, &L, ui->focus_link);
    } else {
      ui->focus_link = -1;
      ui->focus_back = 1;
    }
    ui->last_sound = DP_UI_SND_MOVE;
    return DP_ABOUT_ACT_NONE;
  }

  if (ui_keys & DP_UI_HOME) {
    if (ui->active_sec == 0 && ui->scroll_px == 0 && ui->focus_link < 0 && !ui->focus_back) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->active_sec = 0;
      ui->focus_link = -1;
      ui->focus_back = 0;
      about_set_scroll_target(ui, &L, 0);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_ABOUT_ACT_NONE;
  }
  if (ui_keys & DP_UI_END) {
    if (ui->active_sec == DP_ABOUT_SEC_COUNT - 1 && ui->scroll_px == L.max_scroll &&
        ui->focus_link < 0 && !ui->focus_back) {
      ui->last_sound = DP_UI_SND_EDGE;
    } else {
      ui->active_sec = DP_ABOUT_SEC_COUNT - 1;
      ui->focus_link = -1;
      ui->focus_back = 0;
      about_set_scroll_target(ui, &L, L.max_scroll);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_ABOUT_ACT_NONE;
  }

  /* Back button focused */
  if (ui->focus_back) {
    if (ui_keys & DP_UI_ACTIVATE) {
      ui->last_sound = DP_UI_SND_CLOSE;
      return DP_ABOUT_ACT_BACK;
    }
    if (ui_keys & (DP_UI_UP | DP_UI_LEFT)) {
      ui->focus_back = 0;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & (DP_UI_DOWN | DP_UI_RIGHT)) {
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_ABOUT_ACT_NONE;
    }
    return DP_ABOUT_ACT_NONE;
  }

  /* Prose link focused */
  if (ui->focus_link >= 0) {
    if (ui_keys & DP_UI_ACTIVATE) {
      for (int i = 0; i < L.link_count; i++) {
        if (L.links[i].group == ui->focus_link) return about_activate_link(ui, &L.links[i]);
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      ui->focus_link = -1;
      ui->last_sound = DP_UI_SND_MOVE;
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_UP) {
      if (ui->focus_link > 0) {
        ui->focus_link--;
        about_scroll_link_into_view(ui, &L, ui->focus_link);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_DOWN) {
      if (ui->focus_link + 1 < L.link_groups) {
        ui->focus_link++;
        about_scroll_link_into_view(ui, &L, ui->focus_link);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->focus_link = -1;
        ui->focus_back = 1;
        ui->last_sound = DP_UI_SND_MOVE;
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_RIGHT) {
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_ABOUT_ACT_NONE;
    }
    return DP_ABOUT_ACT_NONE;
  }

  /* Nav rail focused: in narrow mode Right advances active_sec++ (keeping Activate to enter links);
     in wide mode both Right and Activate enter visible links in prose column. */
  if (L.narrow) {
    if (ui_keys & DP_UI_RIGHT) {
      if (ui->active_sec + 1 < DP_ABOUT_SEC_COUNT) {
        ui->active_sec++;
        about_set_scroll_target(ui, &L, L.sec_y[ui->active_sec]);
        about_ensure_nav_visible(ui, &L);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      if (ui->active_sec > 0) {
        ui->active_sec--;
        about_set_scroll_target(ui, &L, L.sec_y[ui->active_sec]);
        about_ensure_nav_visible(ui, &L);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_ACTIVATE) {
      int grp = about_find_section_link(ui, &L);
      if (grp >= 0) {
        ui->focus_link = grp;
        about_scroll_link_into_view(ui, &L, grp);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_ABOUT_ACT_NONE;
    }
  } else {
    if (ui_keys & (DP_UI_RIGHT | DP_UI_ACTIVATE)) {
      int grp = about_find_section_link(ui, &L);
      if (grp >= 0) {
        ui->focus_link = grp;
        about_scroll_link_into_view(ui, &L, grp);
        ui->last_sound = DP_UI_SND_MOVE;
      } else {
        ui->last_sound = DP_UI_SND_EDGE;
      }
      return DP_ABOUT_ACT_NONE;
    }
    if (ui_keys & DP_UI_LEFT) {
      ui->last_sound = DP_UI_SND_EDGE;
      return DP_ABOUT_ACT_NONE;
    }
  }

  if (ui_keys & DP_UI_UP) {
    int step = (L.prose_band_h * 2) / 3;
    if (step < 80) step = 80;
    int sec_top = L.sec_y[ui->active_sec];
    if (ui->scroll_px > sec_top + 16) {
      int next = ui->scroll_px - step;
      if (next < sec_top) next = sec_top;
      about_set_scroll_target(ui, &L, next);
      about_sync_active_from_scroll(ui, &L);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->active_sec > 0) {
      ui->active_sec--;
      about_set_scroll_target(ui, &L, L.sec_y[ui->active_sec]);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->scroll_px > 0) {
      about_set_scroll_target(ui, &L, 0);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->last_sound = DP_UI_SND_EDGE;
    }
    return DP_ABOUT_ACT_NONE;
  }

  if (ui_keys & DP_UI_DOWN) {
    int step = (L.prose_band_h * 2) / 3;
    if (step < 80) step = 80;
    int next_sec_y = (ui->active_sec + 1 < DP_ABOUT_SEC_COUNT) ? L.sec_y[ui->active_sec + 1] : L.content_h;
    /* Scroll within tall sections before jumping to the next section when content overflows prose_band_h */
    if (next_sec_y > ui->scroll_px + L.prose_band_h - 24 && ui->scroll_px < L.max_scroll) {
      int next = ui->scroll_px + step;
      if (ui->active_sec + 1 < DP_ABOUT_SEC_COUNT && next > next_sec_y) next = next_sec_y;
      if (next > L.max_scroll) next = L.max_scroll;
      about_set_scroll_target(ui, &L, next);
      about_sync_active_from_scroll(ui, &L);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->active_sec + 1 < DP_ABOUT_SEC_COUNT) {
      ui->active_sec++;
      about_set_scroll_target(ui, &L, L.sec_y[ui->active_sec]);
      about_ensure_nav_visible(ui, &L);
      ui->last_sound = DP_UI_SND_MOVE;
    } else if (ui->scroll_px < L.max_scroll) {
      about_set_scroll_target(ui, &L, L.max_scroll);
      ui->last_sound = DP_UI_SND_MOVE;
    } else {
      ui->focus_back = 1;
      ui->last_sound = DP_UI_SND_MOVE;
    }
    return DP_ABOUT_ACT_NONE;
  }
  return DP_ABOUT_ACT_NONE;
}
