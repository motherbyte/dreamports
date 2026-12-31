/*
 * Game catalog discovery and entry.md frontmatter parser for the Dreamports
 * native launcher. Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "catalog.h"
#include "loader.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define DP_ENTRY_MAX_FILE_BYTES (256u * 1024u)

static void copy_str(char *dst, size_t dst_size, const char *src) {
  if (!dst || dst_size == 0u) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t len = strlen(src);
  if (len >= dst_size) len = dst_size - 1u;
  if (len > 0u) memcpy(dst, src, len);
  dst[len] = '\0';
}

static void append_text_bounded(char *dst, size_t dst_size, const char *src) {
  if (!dst || dst_size == 0u || !src || !src[0]) return;
  size_t cur = strlen(dst);
  if (cur + 1u >= dst_size) return;
  size_t add = strlen(src);
  if (cur + add >= dst_size) add = dst_size - 1u - cur;
  if (add > 0u) {
    memcpy(dst + cur, src, add);
    dst[cur + add] = '\0';
  }
}

static int ci_cmp(const char *a, const char *b) {
  const unsigned char *pa = (const unsigned char *)(a ? a : "");
  const unsigned char *pb = (const unsigned char *)(b ? b : "");
  while (*pa && *pb) {
    int ca = tolower(*pa);
    int cb = tolower(*pb);
    if (ca != cb) return ca < cb ? -1 : 1;
    pa++;
    pb++;
  }
  if (*pa == *pb) return 0;
  return *pa ? 1 : -1;
}

static int ci_eq(const char *a, const char *b) {
  return ci_cmp(a, b) == 0;
}

static void slugify_ascii(const char *in, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (!in) return;
  size_t pos = 0u;
  int last_dash = 1;
  for (const unsigned char *p = (const unsigned char *)in; *p && pos + 1u < out_size; p++) {
    if (isalnum(*p)) {
      out[pos++] = (char)tolower(*p);
      last_dash = 0;
    } else if (!last_dash) {
      out[pos++] = '-';
      last_dash = 1;
    }
  }
  if (pos > 0u && out[pos - 1u] == '-') pos--;
  out[pos] = '\0';
}

static int parse_hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

static int parse_glow_hex(const char *s, uint32_t *out_rgba) {
  if (!s || !out_rgba) return 0;
  if (s[0] == '#') s++;
  size_t len = strlen(s);
  if (len == 3u) {
    int r = parse_hex_nibble(s[0]);
    int g = parse_hex_nibble(s[1]);
    int b = parse_hex_nibble(s[2]);
    if (r < 0 || g < 0 || b < 0) return 0;
    r = (r << 4) | r;
    g = (g << 4) | g;
    b = (b << 4) | b;
    *out_rgba = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    return 1;
  }
  if (len == 6u) {
    int n[6];
    for (int i = 0; i < 6; i++) {
      n[i] = parse_hex_nibble(s[i]);
      if (n[i] < 0) return 0;
    }
    uint32_t r = (uint32_t)((n[0] << 4) | n[1]);
    uint32_t g = (uint32_t)((n[2] << 4) | n[3]);
    uint32_t b = (uint32_t)((n[4] << 4) | n[5]);
    *out_rgba = 0xFF000000u | (b << 16) | (g << 8) | r;
    return 1;
  }
  return 0;
}

/* `controls: [keyboard, controller, touch]` as DP_CONTROLS_* bits: each word anywhere in the list counts once. */
static uint32_t parse_controls(const char *s) {
  uint32_t bits = 0u;
  if (!s) return 0u;
  char word[32];
  size_t n = 0u;
  for (const char *p = s;; p++) {
    char c = *p;
    int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    if (letter && n + 1u < sizeof word) {
      word[n++] = (char)(c | 0x20);
      continue;
    }
    if (n > 0u) {
      word[n] = '\0';
      if (strcmp(word, "keyboard") == 0) bits |= DP_CONTROLS_KEYBOARD;
      else if (strcmp(word, "controller") == 0) bits |= DP_CONTROLS_CONTROLLER;
      else if (strcmp(word, "touch") == 0) bits |= DP_CONTROLS_TOUCH;
      n = 0u;
    }
    if (!c) break;
  }
  return bits;
}

static int is_regular_file(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
  struct stat st;
  if (stat(path, &st) != 0) return 0;
  return S_ISREG(st.st_mode) ? 1 : 0;
#endif
}

static const char *native_lib_ext(void) {
#if defined(_WIN32)
  return ".dll";
#elif defined(__APPLE__)
  return ".dylib";
#else
  return ".so";
#endif
}

static int has_native_lib_ext(const char *name) {
  if (!name || !name[0] || name[0] == '.') return 0;
  if (strstr(name, ".tmp") != NULL) return 0;
  const char *ext = native_lib_ext();
  size_t nlen = strlen(name);
  size_t elen = strlen(ext);
  if (nlen <= elen) return 0;
  return ci_eq(name + (nlen - elen), ext);
}

static int is_delim_line(const char *line, size_t len, const char *delim3) {
  size_t s = 0u;
  while (s < len && (line[s] == ' ' || line[s] == '\t')) s++;
  size_t e = len;
  while (e > s && (line[e - 1u] == ' ' || line[e - 1u] == '\t')) e--;
  return (e - s) == 3u && memcmp(line + s, delim3, 3u) == 0;
}

typedef struct yaml_line {
  size_t indent;
  const char *text;
  size_t len;
} yaml_line;

static void parse_scalar_value(const char *raw, size_t raw_len, char *out, size_t out_size, int *out_block_mode) {
  if (out_block_mode) *out_block_mode = 0;
  if (!out || out_size == 0u) return;
  out[0] = '\0';

  size_t s = 0u;
  while (s < raw_len && (raw[s] == ' ' || raw[s] == '\t')) s++;
  size_t e = raw_len;
  while (e > s && (raw[e - 1u] == ' ' || raw[e - 1u] == '\t')) e--;
  if (s >= e) return;

  char q = raw[s];
  if (q == '"' || q == '\'') {
    size_t pos = 0u;
    size_t i = s + 1u;
    while (i < e && pos + 1u < out_size) {
      if (q == '\'') {
        if (raw[i] == '\'') {
          if (i + 1u < e && raw[i + 1u] == '\'') {
            out[pos++] = '\'';
            i += 2u;
            continue;
          }
          break;
        }
        out[pos++] = raw[i++];
      } else {
        if (raw[i] == '"') break;
        if (raw[i] == '\\' && i + 1u < e) {
          char esc = raw[i + 1u];
          if (esc == 'n' || esc == 'r') out[pos++] = ' ';
          else if (esc == 't') out[pos++] = ' ';
          else if (esc == '"' || esc == '\\' || esc == '/') out[pos++] = esc;
          else out[pos++] = esc;
          i += 2u;
          continue;
        }
        out[pos++] = raw[i++];
      }
    }
    out[pos] = '\0';
    return;
  }

  if (q == '>' || q == '|') {
    int ok = 1;
    for (size_t k = s + 1u; k < e; k++) {
      if (raw[k] == '#') break;
      if (raw[k] != '-' && raw[k] != '+' && raw[k] != ' ' && raw[k] != '\t' && !isdigit((unsigned char)raw[k])) {
        ok = 0;
        break;
      }
    }
    if (ok && out_block_mode) {
      *out_block_mode = (q == '|') ? 2 : 1;
      return;
    }
  }

  if (raw[s] == '#' && (s + 1u == e || raw[s + 1u] == ' ' || raw[s + 1u] == '\t')) return;

  /* Strip unquoted YAML inline comments preceded by whitespace, preserving '#hex'. */
  size_t end = e;
  for (size_t i = s + 1u; i < e; i++) {
    if (raw[i] == '#' && (raw[i - 1u] == ' ' || raw[i - 1u] == '\t')) {
      end = i;
      break;
    }
  }
  while (end > s && (raw[end - 1u] == ' ' || raw[end - 1u] == '\t')) end--;
  size_t copy_len = end - s;
  if (copy_len >= out_size) copy_len = out_size - 1u;
  if (copy_len > 0u) memcpy(out, raw + s, copy_len);
  out[copy_len] = '\0';
}

static size_t collect_block_scalar(
  const yaml_line *lines,
  size_t line_count,
  size_t idx,
  size_t parent_indent,
  char *out,
  size_t out_size
) {
  if (!out || out_size == 0u) return idx;
  out[0] = '\0';
  size_t i = idx;
  size_t content_indent = 0u;
  while (i < line_count) {
    const yaml_line *ln = &lines[i];
    if (ln->len == 0u) {
      if (out[0]) append_text_bounded(out, out_size, " ");
      i++;
      continue;
    }
    if (ln->indent <= parent_indent) break;
    if (content_indent == 0u) content_indent = ln->indent;
    size_t skip = ln->indent >= content_indent ? content_indent : ln->indent;
    const char *p = ln->text + skip;
    size_t plen = ln->len - skip;
    while (plen > 0u && (*p == ' ' || *p == '\t')) {
      p++;
      plen--;
    }
    while (plen > 0u && (p[plen - 1u] == ' ' || p[plen - 1u] == '\t')) plen--;
    if (plen > 0u) {
      if (out[0]) append_text_bounded(out, out_size, " ");
      char seg[512];
      size_t slen = plen < sizeof seg - 1u ? plen : sizeof seg - 1u;
      memcpy(seg, p, slen);
      seg[slen] = '\0';
      append_text_bounded(out, out_size, seg);
    }
    i++;
  }
  return i;
}

static int split_kv(const char *s, size_t len, char *key, size_t key_size, const char **val, size_t *val_len) {
  size_t colon = 0u;
  int found = 0;
  for (size_t i = 0u; i < len; i++) {
    if (s[i] == ':' && (i + 1u == len || s[i + 1u] == ' ' || s[i + 1u] == '\t')) {
      colon = i;
      found = 1;
      break;
    }
  }
  if (!found || colon == 0u) return 0;
  size_t kend = colon;
  while (kend > 0u && (s[kend - 1u] == ' ' || s[kend - 1u] == '\t')) kend--;
  size_t kstart = 0u;
  while (kstart < kend && (s[kstart] == ' ' || s[kstart] == '\t')) kstart++;
  if (kend <= kstart) return 0;
  size_t klen = kend - kstart;
  if (klen >= key_size) klen = key_size - 1u;
  memcpy(key, s + kstart, klen);
  key[klen] = '\0';
  *val = s + colon + 1u;
  *val_len = len - (colon + 1u);
  return 1;
}

/* one field of an extra in an entry; `screen:` with nothing after it opens the extra's own capture */
static void entry_extra_field(dp_entry_extra *ex, const char *key, const char *parsed, int *in_screen) {
  *in_screen = 0;
  if (strcmp(key, "name") == 0) copy_str(ex->name, sizeof ex->name, parsed);
  else if (strcmp(key, "text") == 0) copy_str(ex->text, sizeof ex->text, parsed);
  else if (strcmp(key, "needs") == 0) copy_str(ex->needs, sizeof ex->needs, parsed);
  else if (strcmp(key, "icon") == 0) copy_str(ex->icon, sizeof ex->icon, parsed);
  else if (strcmp(key, "screen") == 0 && !parsed[0]) *in_screen = 1;
}

/* A capture's name in the media folder from what an entry writes, `/media/<name>`: only a plain file name is taken, so
   an entry can't point outside the folder. */
static void media_name(const char *url, char *out, size_t n) {
  if (!out || !n) return;
  out[0] = '\0';
  static const char prefix[] = "/media/";
  if (!url || strncmp(url, prefix, sizeof prefix - 1u) != 0) return;
  const char *name = url + sizeof prefix - 1u;
  size_t len = strlen(name);
  if (!len || len >= n || name[0] == '.') return;
  for (size_t i = 0; i < len; i++) {
    char c = name[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
      return;
    }
  }
  if (strstr(name, "..")) return;
  memcpy(out, name, len + 1u);
}

int dp_catalog_media_path(const dp_catalog *cat, const char *name, const char *suffix, char *out, size_t n) {
  if (!out || !n) return 0;
  out[0] = '\0';
  if (!cat || !name || !name[0]) return 0;
  const char *dir = cat->media_dir[0] ? cat->media_dir : "public/media";
  int w = snprintf(out, n, "%s/%s%s", dir, name, suffix ? suffix : "");
  if (w < 0 || (size_t)w >= n) {
    out[0] = '\0';
    return 0;
  }
  return 1;
}

int dp_entry_parse_text(const char *text, size_t len, dp_entry_meta *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (!text || len == 0u) return 0;

  /* Strip optional UTF-8 BOM. */
  if (len >= 3u && (unsigned char)text[0] == 0xEFu &&
      (unsigned char)text[1] == 0xBBu && (unsigned char)text[2] == 0xBFu) {
    text += 3u;
    len -= 3u;
  }

  size_t line_cap = 256u;
  yaml_line *lines = (yaml_line *)calloc(line_cap, sizeof(yaml_line));
  if (!lines) return 0;

  size_t pos = 0u;
  /* Find opening `---` line cleanly. */
  int found_open = 0;
  while (pos < len) {
    size_t lstart = pos;
    while (pos < len && text[pos] != '\n' && text[pos] != '\r') pos++;
    size_t llen = pos - lstart;
    if (pos < len && text[pos] == '\r') pos++;
    if (pos < len && text[pos] == '\n') pos++;

    size_t t = 0u;
    while (t < llen && (text[lstart + t] == ' ' || text[lstart + t] == '\t')) t++;
    if (t == llen) continue;
    if (is_delim_line(text + lstart, llen, "---")) {
      found_open = 1;
    }
    break;
  }

  if (!found_open) {
    free(lines);
    return 0;
  }

  size_t nlines = 0u;
  int found_close = 0;
  while (pos < len) {
    size_t lstart = pos;
    while (pos < len && text[pos] != '\n' && text[pos] != '\r') pos++;
    size_t llen = pos - lstart;
    if (pos < len && text[pos] == '\r') pos++;
    if (pos < len && text[pos] == '\n') pos++;

    if (is_delim_line(text + lstart, llen, "---") || is_delim_line(text + lstart, llen, "...")) {
      found_close = 1;
      break;
    }

    size_t indent = 0u;
    while (indent < llen && (text[lstart + indent] == ' ' || text[lstart + indent] == '\t')) indent++;
    if (nlines == line_cap) {
      size_t new_cap = line_cap * 2u;
      if (new_cap > 8192u) break;
      yaml_line *grown = (yaml_line *)realloc(lines, new_cap * sizeof(yaml_line));
      if (!grown) break;
      lines = grown;
      line_cap = new_cap;
    }
    lines[nlines].indent = indent;
    lines[nlines].text = text + lstart;
    lines[nlines].len = (indent == llen) ? 0u : llen;
    nlines++;
  }

  if (!found_close) {
    free(lines);
    return 0;
  }

  out->has_frontmatter = 1;

  /* Capture optional markdown body text after the closing `---` line */
  if (pos < len) {
    while (pos < len && (text[pos] == '\r' || text[pos] == '\n' || text[pos] == ' ' || text[pos] == '\t')) pos++;
    size_t blen = len - pos;
    while (blen > 0u && (text[pos + blen - 1u] == '\r' || text[pos + blen - 1u] == '\n' ||
                         text[pos + blen - 1u] == ' ' || text[pos + blen - 1u] == '\t')) {
      blen--;
    }
    if (blen > 0u) {
      if (blen >= sizeof out->body) blen = sizeof out->body - 1u;
      memcpy(out->body, text + pos, blen);
      out->body[blen] = '\0';
    }
  }

  enum { SEC_TOP = 0, SEC_OWN_COPY = 1, SEC_EXTRAS = 2, SEC_FACTS = 3, SEC_SOURCES = 4, SEC_IGNORE = 5, SEC_SCREEN = 6 } section = SEC_TOP;
  int x_screen = 0; /* in an extra's `screen:` */
  size_t section_indent = 0u;
  size_t item_indent = 0u;
  size_t field_indent = 0u;
  int have_field_indent = 0;
  int cur_item = -1;

  size_t i = 0u;
  while (i < nlines) {
    const yaml_line *ln = &lines[i];
    if (ln->len == 0u) {
      i++;
      continue;
    }
    const char *content = ln->text + ln->indent;
    size_t clen = ln->len - ln->indent;
    if (content[0] == '#') {
      i++;
      continue;
    }

    if (ln->indent == 0u && content[0] != '-') {
      section = SEC_TOP;
      cur_item = -1;
      char key[64];
      const char *val = NULL;
      size_t vlen = 0u;
      if (!split_kv(content, clen, key, sizeof key, &val, &vlen)) {
        i++;
        continue;
      }

      char parsed[512];
      int block_mode = 0;
      parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
      if (block_mode != 0) {
        i = collect_block_scalar(lines, nlines, i + 1u, 0u, parsed, sizeof parsed);
      } else {
        i++;
      }

      if (strcmp(key, "title") == 0) copy_str(out->title, sizeof out->title, parsed);
      else if (strcmp(key, "platform") == 0) copy_str(out->platform, sizeof out->platform, parsed);
      else if (strcmp(key, "year") == 0) copy_str(out->year, sizeof out->year, parsed);
      else if (strcmp(key, "developer") == 0) copy_str(out->developer, sizeof out->developer, parsed);
      else if (strcmp(key, "publisher") == 0) copy_str(out->publisher, sizeof out->publisher, parsed);
      else if (strcmp(key, "summary") == 0) copy_str(out->summary, sizeof out->summary, parsed);
      else if (strcmp(key, "needs") == 0) copy_str(out->needs, sizeof out->needs, parsed);
      else if (strcmp(key, "lead") == 0) copy_str(out->lead, sizeof out->lead, parsed);
      else if (strcmp(key, "kit") == 0) copy_str(out->kit, sizeof out->kit, parsed);
      else if (strcmp(key, "preview") == 0) copy_str(out->preview, sizeof out->preview, parsed);
      else if (strcmp(key, "issue") == 0) out->issue = atoi(parsed);
      else if (strcmp(key, "controls") == 0) out->controls = parse_controls(parsed);
      else if (strcmp(key, "glow") == 0) {
        if (parse_glow_hex(parsed, &out->glow_rgba)) out->has_glow = 1;
      } else if (strcmp(key, "early") == 0) {
        if (ci_eq(parsed, "true") || strcmp(parsed, "1") == 0 || ci_eq(parsed, "yes")) out->is_early = 1;
      } else if (strcmp(key, "released") == 0) {
        if (ci_eq(parsed, "false") || strcmp(parsed, "0") == 0 || ci_eq(parsed, "no")) out->is_early = 1;
      } else if (strcmp(key, "screen") == 0) {
        /* a real capture for its card, which gives it its place in Make (isBeingMade) */
        out->has_screen = 1;
        if (!parsed[0]) section = SEC_SCREEN;
      } else if (strcmp(key, "ownCopy") == 0 && !parsed[0]) {
        section = SEC_OWN_COPY;
        section_indent = 0u;
      } else if (strcmp(key, "extras") == 0 && !parsed[0]) {
        section = SEC_EXTRAS;
        section_indent = 0u;
        item_indent = 0u;
        have_field_indent = 0;
        cur_item = -1;
      } else if (strcmp(key, "facts") == 0 && !parsed[0]) {
        section = SEC_FACTS;
        section_indent = 0u;
        item_indent = 0u;
        have_field_indent = 0;
        cur_item = -1;
      } else if (strcmp(key, "sources") == 0 && !parsed[0]) {
        section = SEC_SOURCES;
        section_indent = 0u;
        item_indent = 0u;
        have_field_indent = 0;
        cur_item = -1;
      } else if (!parsed[0]) {
        section = SEC_IGNORE;
        section_indent = 0u;
      }
      continue;
    }

    if (section == SEC_SCREEN) {
      char key[64];
      const char *val = NULL;
      size_t vlen = 0u;
      if (split_kv(content, clen, key, sizeof key, &val, &vlen)) {
        char parsed[256];
        int block_mode = 0;
        parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
        if (strcmp(key, "clip") == 0) copy_str(out->clip, sizeof out->clip, parsed);
        else if (strcmp(key, "still") == 0) copy_str(out->still, sizeof out->still, parsed);
      }
      i++;
      continue;
    }

    /* an extra's own capture: `screen:` with `clip:` and `still:` under it */
    if (section == SEC_EXTRAS && x_screen && cur_item >= 0 && have_field_indent && ln->indent > field_indent &&
        content[0] != '-') {
      char key[64];
      const char *val = NULL;
      size_t vlen = 0u;
      if (split_kv(content, clen, key, sizeof key, &val, &vlen)) {
        char parsed[256];
        int block_mode = 0;
        parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
        dp_entry_extra *ex = &out->extras[cur_item];
        if (strcmp(key, "clip") == 0) copy_str(ex->clip, sizeof ex->clip, parsed);
        else if (strcmp(key, "still") == 0) copy_str(ex->still, sizeof ex->still, parsed);
      }
      i++;
      continue;
    }

    if (section == SEC_OWN_COPY) {
      if (section_indent == 0u) section_indent = ln->indent;
      if (ln->indent == section_indent && content[0] != '-') {
        char key[64];
        const char *val = NULL;
        size_t vlen = 0u;
        if (split_kv(content, clen, key, sizeof key, &val, &vlen)) {
          char parsed[256];
          int block_mode = 0;
          parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
          if (block_mode != 0) i = collect_block_scalar(lines, nlines, i + 1u, ln->indent, parsed, sizeof parsed);
          else i++;
          if (strcmp(key, "confirm") == 0 && parsed[0]) {
            copy_str(out->own_copy_confirm, sizeof out->own_copy_confirm, parsed);
          }
          continue;
        }
      }
      i++;
      continue;
    }

    if (section == SEC_EXTRAS || section == SEC_FACTS || section == SEC_SOURCES) {
      if (content[0] == '-' && (clen == 1u || content[1] == ' ' || content[1] == '\t')) {
        if (item_indent == 0u || ln->indent <= item_indent) {
          item_indent = ln->indent;
          have_field_indent = 0;
          x_screen = 0;
          if (section == SEC_EXTRAS) {
            if (out->extra_count < DP_ENTRY_MAX_EXTRAS) {
              cur_item = (int)out->extra_count++;
              memset(&out->extras[cur_item], 0, sizeof out->extras[cur_item]);
            } else cur_item = -1;
          } else if (section == SEC_FACTS) {
            if (out->fact_count < DP_ENTRY_MAX_FACTS) {
              cur_item = (int)out->fact_count++;
              memset(&out->facts[cur_item], 0, sizeof out->facts[cur_item]);
            } else cur_item = -1;
          } else {
            if (out->source_count < DP_ENTRY_MAX_SOURCES) {
              cur_item = (int)out->source_count++;
              memset(&out->sources[cur_item], 0, sizeof out->sources[cur_item]);
            } else cur_item = -1;
          }
          const char *rest = content + 1u;
          size_t rlen = clen - 1u;
          while (rlen > 0u && (*rest == ' ' || *rest == '\t')) {
            field_indent = (size_t)(rest - ln->text) + 1u;
            rest++;
            rlen--;
          }
          have_field_indent = (rlen > 0u) ? 1 : 0;
          char key[64];
          const char *val = NULL;
          size_t vlen = 0u;
          if (cur_item >= 0 && split_kv(rest, rlen, key, sizeof key, &val, &vlen)) {
            char parsed[512];
            int block_mode = 0;
            parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
            if (block_mode != 0) i = collect_block_scalar(lines, nlines, i + 1u, field_indent, parsed, sizeof parsed);
            else i++;
            if (section == SEC_EXTRAS) {
              entry_extra_field(&out->extras[cur_item], key, parsed, &x_screen);
            } else if (section == SEC_FACTS) {
              if (strcmp(key, "label") == 0) copy_str(out->facts[cur_item].label, sizeof out->facts[cur_item].label, parsed);
              else if (strcmp(key, "value") == 0) copy_str(out->facts[cur_item].value, sizeof out->facts[cur_item].value, parsed);
              else if (strcmp(key, "href") == 0) copy_str(out->facts[cur_item].href, sizeof out->facts[cur_item].href, parsed);
              else if (strcmp(key, "note") == 0) copy_str(out->facts[cur_item].note, sizeof out->facts[cur_item].note, parsed);
            } else {
              if (strcmp(key, "name") == 0) copy_str(out->sources[cur_item].name, sizeof out->sources[cur_item].name, parsed);
              else if (strcmp(key, "href") == 0) copy_str(out->sources[cur_item].href, sizeof out->sources[cur_item].href, parsed);
              else if (strcmp(key, "license") == 0) copy_str(out->sources[cur_item].license, sizeof out->sources[cur_item].license, parsed);
              else if (strcmp(key, "use") == 0) copy_str(out->sources[cur_item].use, sizeof out->sources[cur_item].use, parsed);
            }
            continue;
          }
        }
        i++;
        continue;
      }

      if (cur_item >= 0 && (!have_field_indent || ln->indent == field_indent)) {
        if (!have_field_indent && ln->indent > item_indent) {
          field_indent = ln->indent;
          have_field_indent = 1;
        }
        char key[64];
        const char *val = NULL;
        size_t vlen = 0u;
        if (split_kv(content, clen, key, sizeof key, &val, &vlen)) {
          char parsed[512];
          int block_mode = 0;
          parse_scalar_value(val, vlen, parsed, sizeof parsed, &block_mode);
          if (block_mode != 0) i = collect_block_scalar(lines, nlines, i + 1u, ln->indent, parsed, sizeof parsed);
          else i++;
          if (section == SEC_EXTRAS) {
            entry_extra_field(&out->extras[cur_item], key, parsed, &x_screen);
          } else if (section == SEC_FACTS) {
            if (strcmp(key, "label") == 0) copy_str(out->facts[cur_item].label, sizeof out->facts[cur_item].label, parsed);
            else if (strcmp(key, "value") == 0) copy_str(out->facts[cur_item].value, sizeof out->facts[cur_item].value, parsed);
            else if (strcmp(key, "href") == 0) copy_str(out->facts[cur_item].href, sizeof out->facts[cur_item].href, parsed);
            else if (strcmp(key, "note") == 0) copy_str(out->facts[cur_item].note, sizeof out->facts[cur_item].note, parsed);
          } else {
            if (strcmp(key, "name") == 0) copy_str(out->sources[cur_item].name, sizeof out->sources[cur_item].name, parsed);
            else if (strcmp(key, "href") == 0) copy_str(out->sources[cur_item].href, sizeof out->sources[cur_item].href, parsed);
            else if (strcmp(key, "license") == 0) copy_str(out->sources[cur_item].license, sizeof out->sources[cur_item].license, parsed);
            else if (strcmp(key, "use") == 0) copy_str(out->sources[cur_item].use, sizeof out->sources[cur_item].use, parsed);
          }
          continue;
        }
      }
      i++;
      continue;
    }

    (void)section_indent;
    i++;
  }

  free(lines);
  return 1;
}

int dp_entry_load_file(const char *path, dp_entry_meta *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (!is_regular_file(path)) return 0;

  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long raw_sz = ftell(f);
  if (raw_sz <= 0) {
    fclose(f);
    return 0;
  }
  size_t read_sz = (size_t)raw_sz;
  if (read_sz > DP_ENTRY_MAX_FILE_BYTES) read_sz = DP_ENTRY_MAX_FILE_BYTES;
  rewind(f);

  char *buf = (char *)malloc(read_sz + 1u);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t got = fread(buf, 1u, read_sz, f);
  fclose(f);
  buf[got] = '\0';

  int ok = dp_entry_parse_text(buf, got, out);
  free(buf);
  return ok;
}

/* ------------------------------------------------------------------------------------------------------------------
 * A game's proof, read from its own files: how much of its code is ported and whether anything is left to do, as the
 * site works them out (proofOf, hasCode and leftToDo in src/lib/entries.mjs), with no site asked. Only what the row
 * needs is read: the code map's functions and their sizes, the functions a port map names and its stops, and what
 * progress.json says was played.
 * ------------------------------------------------------------------------------------------------------------------ */

#define DP_PROOF_MAX_FILE_BYTES (16u * 1024u * 1024u)
#define DP_PROOF_ADDRESS 64u

typedef struct proof_function {
  char address[DP_PROOF_ADDRESS];
  double size;
  unsigned char named;
  unsigned char stopped;
} proof_function;

typedef struct proof_functions {
  proof_function *list;
  size_t count;
  size_t capacity;
} proof_functions;

/* a whole file with a 0 after it, or NULL */
static char *proof_file(const char *path, size_t *out_len) {
  if (out_len) *out_len = 0u;
  if (!is_regular_file(path)) return NULL;
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return NULL;
  }
  long size = ftell(f);
  if (size <= 0 || (unsigned long)size > DP_PROOF_MAX_FILE_BYTES) {
    fclose(f);
    return NULL;
  }
  rewind(f);
  char *text = (char *)malloc((size_t)size + 1u);
  if (!text) {
    fclose(f);
    return NULL;
  }
  size_t got = fread(text, 1u, (size_t)size, f);
  fclose(f);
  text[got] = '\0';
  if (out_len) *out_len = got;
  return text;
}

static const char *pj_ws(const char *p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
  return p;
}

/* A string, kept in `out` when there is room for it. An address has nothing to escape, so what follows a backslash is
 * kept as it is written. */
static int pj_string(const char **pp, const char *end, char *out, size_t cap) {
  const char *p = *pp;
  if (p >= end || *p != '"') return 0;
  p++;
  size_t n = 0u;
  while (p < end && *p != '"') {
    if (*p == '\\' && p + 1 < end) p++;
    if (out && n + 1u < cap) out[n++] = *p;
    p++;
  }
  if (p >= end) return 0;
  if (out && cap > 0u) out[n] = '\0';
  *pp = p + 1;
  return 1;
}

/* steps over any value */
static int pj_skip(const char **pp, const char *end) {
  const char *p = pj_ws(*pp, end);
  if (p >= end) return 0;
  if (*p == '"') {
    if (!pj_string(&p, end, NULL, 0u)) return 0;
  } else if (*p == '{' || *p == '[') {
    int depth = 0;
    while (p < end) {
      if (*p == '"') {
        if (!pj_string(&p, end, NULL, 0u)) return 0;
        continue;
      }
      if (*p == '{' || *p == '[') depth++;
      if (*p == '}' || *p == ']') depth--;
      p++;
      if (depth == 0) break;
    }
    if (depth != 0) return 0;
  } else {
    while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
  }
  *pp = p;
  return 1;
}

/* where the value of `key` starts in the object that starts at `p`, or NULL */
static const char *pj_member(const char *p, const char *end, const char *key) {
  if (!p) return NULL;
  p = pj_ws(p, end);
  if (p >= end || *p != '{') return NULL;
  p++;
  for (;;) {
    char name[64];
    p = pj_ws(p, end);
    if (p >= end || *p == '}') return NULL;
    if (!pj_string(&p, end, name, sizeof name)) return NULL;
    p = pj_ws(p, end);
    if (p >= end || *p != ':') return NULL;
    p = pj_ws(p + 1, end);
    if (strcmp(name, key) == 0) return p;
    if (!pj_skip(&p, end)) return NULL;
    p = pj_ws(p, end);
    if (p < end && *p == ',') p++;
  }
}

/* a number where `p` is, or `none` */
static double pj_number(const char *p, const char *end, double none) {
  if (!p) return none;
  p = pj_ws(p, end);
  if (p >= end || !(*p == '-' || (*p >= '0' && *p <= '9'))) return none;
  return strtod(p, NULL);
}

typedef void (*pj_row)(void *with, const char *first, double second);

/* Each row of a list of rows, such as ["08000210", 232]: its first value when that is a string, or "" when it is
 * anything else, and its second when that is a number, or 0. Returns how many rows there were. */
static size_t pj_rows(const char *p, const char *end, pj_row each, void *with) {
  size_t rows = 0u;
  if (!p) return 0u;
  p = pj_ws(p, end);
  if (p >= end || *p != '[') return 0u;
  p++;
  for (;;) {
    p = pj_ws(p, end);
    if (p >= end || *p == ']') return rows;
    if (*p == ',') {
      p++;
      continue;
    }
    if (*p != '[') {
      if (!pj_skip(&p, end)) return rows;
      rows++;
      if (each) each(with, "", 0.0);
      continue;
    }
    char first[DP_PROOF_ADDRESS];
    double second = 0.0;
    int at = 0;
    first[0] = '\0';
    p++;
    for (;;) {
      p = pj_ws(p, end);
      if (p >= end) return rows;
      if (*p == ']') {
        p++;
        break;
      }
      if (*p == ',') {
        p++;
        continue;
      }
      if (at == 0 && *p == '"') {
        if (!pj_string(&p, end, first, sizeof first)) return rows;
      } else {
        if (at == 1) second = pj_number(p, end, 0.0);
        if (!pj_skip(&p, end)) return rows;
      }
      at++;
    }
    rows++;
    if (each) each(with, first, second);
  }
}

static void proof_add_function(void *with, const char *address, double size) {
  proof_functions *fns = (proof_functions *)with;
  if (!address[0]) return;
  if (fns->count == fns->capacity) {
    size_t grown = fns->capacity ? fns->capacity * 2u : 1024u;
    proof_function *list = (proof_function *)realloc(fns->list, grown * sizeof *list);
    if (!list) return;
    fns->list = list;
    fns->capacity = grown;
  }
  proof_function *fn = &fns->list[fns->count++];
  memset(fn, 0, sizeof *fn);
  copy_str(fn->address, sizeof fn->address, address);
  fn->size = size;
}

static int proof_by_address(const void *a, const void *b) {
  return strcmp(((const proof_function *)a)->address, ((const proof_function *)b)->address);
}

static proof_function *proof_find(proof_functions *fns, const char *address) {
  proof_function key;
  if (!fns->count || !address[0]) return NULL;
  copy_str(key.address, sizeof key.address, address);
  return (proof_function *)bsearch(&key, fns->list, fns->count, sizeof key, proof_by_address);
}

static void proof_name(void *with, const char *address, double unused) {
  proof_function *fn = proof_find((proof_functions *)with, address);
  (void)unused;
  if (fn) fn->named = 1;
}

static void proof_stop(void *with, const char *address, double unused) {
  proof_function *fn = proof_find((proof_functions *)with, address);
  (void)unused;
  if (fn) fn->stopped = 1;
}

/* Code ported in one version, in hundredths of a percent: the size of the functions its port map names, but those with
 * a stop in them, over the size of every function of the code map (measure and portedFunctions). */
static int proof_ported(proof_functions *fns, const char *port_map_path, size_t *out_stops, size_t *out_unnamed) {
  size_t len = 0u, stops = 0u, unnamed = 0u;
  for (size_t i = 0u; i < fns->count; i++) fns->list[i].named = fns->list[i].stopped = 0;
  char *text = proof_file(port_map_path, &len);
  if (text) {
    (void)pj_rows(pj_member(text, text + len, "functions"), text + len, proof_name, fns);
    stops = pj_rows(pj_member(text, text + len, "stops"), text + len, proof_stop, fns);
    free(text);
  }
  double total = 0.0, ported = 0.0;
  for (size_t i = 0u; i < fns->count; i++) {
    const proof_function *fn = &fns->list[i];
    total += fn->size;
    if (fn->named && !fn->stopped) ported += fn->size;
    if (!fn->named) unnamed++;
  }
  if (out_stops) *out_stops = stops;
  if (out_unnamed) *out_unnamed = unnamed;
  /* as share() in entries.mjs has it: rounded as JavaScript's Math.round does, and short of the whole, however little,
   * 99.99% at most (#3039) */
  int share = total > 0.0 ? (int)(ported / total * 10000.0 + 0.5) : 0;
  return share == 10000 && ported < total ? 9999 : share;
}

static int proof_path(char *out, const char *game_dir, const char *file) {
  return snprintf(out, DP_CATALOG_PATH_MAX, "%s/%s", game_dir, file) < (int)DP_CATALOG_PATH_MAX;
}

typedef struct raw_part_spec {
  char name[128];
  char recording[96];
  char reaches[64];
  int has_frames;
  int from_frame;
  int to_frame;
} raw_part_spec;

static raw_part_spec *proof_parse_parts(const char *parts_path, uint32_t *out_count) {
  *out_count = 0u;
  size_t len = 0u;
  char *text = proof_file(parts_path, &len);
  if (!text) return NULL;
  const char *end = text + len;
  const char *p = pj_member(text, end, "parts");
  if (!p) { free(text); return NULL; }
  p = pj_ws(p, end);
  if (p >= end || *p != '[') { free(text); return NULL; }
  p++;

  raw_part_spec *list = NULL;
  uint32_t count = 0u, cap = 0u;
  for (;;) {
    p = pj_ws(p, end);
    if (p >= end || *p == ']') break;
    if (*p == ',') { p++; continue; }
    if (*p != '{') { if (!pj_skip(&p, end)) break; continue; }
    const char *obj = p;
    if (!pj_skip(&p, end)) break;
    const char *oend = p;

    if (count == cap) {
      uint32_t ncap = cap ? cap * 2u : 32u;
      raw_part_spec *grown = (raw_part_spec *)realloc(list, (size_t)ncap * sizeof *grown);
      if (!grown) break;
      list = grown;
      cap = ncap;
    }
    raw_part_spec *sp = &list[count];
    memset(sp, 0, sizeof *sp);
    const char *v = pj_member(obj, oend, "name");
    if (v && *v == '"') (void)pj_string(&v, oend, sp->name, sizeof sp->name);
    v = pj_member(obj, oend, "recording");
    if (v && *v == '"') (void)pj_string(&v, oend, sp->recording, sizeof sp->recording);
    v = pj_member(obj, oend, "reaches");
    if (v && *v == '"') (void)pj_string(&v, oend, sp->reaches, sizeof sp->reaches);
    v = pj_member(obj, oend, "frames");
    if (v) {
      v = pj_ws(v, oend);
      if (v < oend && *v == '[') {
        v = pj_ws(v + 1, oend);
        double a = pj_number(v, oend, -1.0);
        if (pj_skip(&v, oend)) {
          v = pj_ws(v, oend);
          if (v < oend && *v == ',') {
            v = pj_ws(v + 1, oend);
            double b = pj_number(v, oend, -1.0);
            if (a >= 0.0 && b >= a) {
              sp->has_frames = 1;
              sp->from_frame = (int)(a + 0.5);
              sp->to_frame = (int)(b + 0.5);
            }
          }
        }
      }
    }
    if (sp->name[0]) count++;
  }
  free(text);
  *out_count = count;
  return list;
}

/* Finds the first [a, b] pair in a "differs" array overlapping [from, to], returning max(a, from) or -1. */
static int proof_find_diff(const char *differs_val, const char *end, int from, int to) {
  if (!differs_val) return -1;
  const char *p = pj_ws(differs_val, end);
  if (p >= end || *p != '[') return -1;
  p++;
  for (;;) {
    p = pj_ws(p, end);
    if (p >= end || *p == ']') return -1;
    if (*p == ',') { p++; continue; }
    if (*p != '[') { if (!pj_skip(&p, end)) return -1; continue; }
    p = pj_ws(p + 1, end);
    double a = pj_number(p, end, -1.0);
    if (!pj_skip(&p, end)) return -1;
    p = pj_ws(p, end);
    double b = -1.0;
    if (p < end && *p == ',') {
      p = pj_ws(p + 1, end);
      b = pj_number(p, end, -1.0);
      if (!pj_skip(&p, end)) return -1;
    }
    p = pj_ws(p, end);
    if (p < end && *p == ']') p++;
    int ai = (int)(a + 0.5), bi = (int)(b + 0.5);
    if (a >= 0.0 && b >= 0.0 && bi >= from && ai <= to) return ai > from ? ai : from;
  }
}

/* Checks whether `reached[target]` has a frame within [from, to]. */
static int proof_is_reached(const char *rec_obj, const char *rec_end, const char *target, int from, int to) {
  if (!target || !target[0]) return 1;
  const char *reached = pj_member(rec_obj, rec_end, "reached");
  if (!reached) return 0;
  const char *v = pj_member(reached, rec_end, target);
  if (!v) return 0;
  v = pj_ws(v, rec_end);
  if (v < rec_end && (*v == '-' || (*v >= '0' && *v <= '9'))) {
    int f = (int)(pj_number(v, rec_end, -1.0) + 0.5);
    return f >= from && f <= to;
  }
  if (v < rec_end && *v == '[') {
    v++;
    for (;;) {
      v = pj_ws(v, rec_end);
      if (v >= rec_end || *v == ']') break;
      if (*v == ',') { v++; continue; }
      int f = (int)(pj_number(v, rec_end, -1.0) + 0.5);
      if (f >= from && f <= to) return 1;
      if (!pj_skip(&v, rec_end)) break;
    }
  }
  return 0;
}

/* Checks recording JSON for `onlyInOriginal` gaps in (from, to] and `fromStartPoint` markers <= from. */
static void proof_check_recording_file(
  const char *game_dir,
  const char *rec_name,
  int from,
  int to,
  int *out_gap,
  int *out_from_start
) {
  *out_gap = -1;
  *out_from_start = 0;
  if (!rec_name || !rec_name[0]) return;
  char *rpath = (char *)malloc(DP_CATALOG_PATH_MAX);
  if (!rpath) return;
  if (snprintf(rpath, DP_CATALOG_PATH_MAX, "%s/proof/recordings/%s.json", game_dir, rec_name) >= (int)DP_CATALOG_PATH_MAX) {
    free(rpath);
    return;
  }
  size_t len = 0u;
  char *text = proof_file(rpath, &len);
  free(rpath);
  if (!text) return;
  const char *end = text + len;

  const char *st = pj_member(text, end, "start");
  if (st && *st == '"') {
    char sbuf[16];
    if (pj_string(&st, end, sbuf, sizeof sbuf) && sbuf[0]) *out_from_start = 1;
  }
  if (!*out_from_start) {
    const char *sets = pj_member(text, end, "sets");
    if (sets) {
      const char *p = pj_ws(sets, end);
      if (p < end && *p == '[') {
        p++;
        for (;;) {
          p = pj_ws(p, end);
          if (p >= end || *p == ']') break;
          if (*p == ',') { p++; continue; }
          const char *obj = p;
          if (!pj_skip(&p, end)) break;
          double fr = pj_number(pj_member(obj, p, "frame"), p, 1e18);
          if (fr <= (double)from) { *out_from_start = 1; break; }
        }
      }
    }
  }
  const char *oio = pj_member(text, end, "onlyInOriginal");
  if (oio) {
    const char *p = pj_ws(oio, end);
    if (p < end && *p == '[') {
      p++;
      for (;;) {
        p = pj_ws(p, end);
        if (p >= end || *p == ']') break;
        if (*p == ',') { p++; continue; }
        const char *obj = p;
        if (!pj_skip(&p, end)) break;
        double at = pj_number(pj_member(obj, p, "at"), p, -1.0);
        int ati = (int)(at + 0.5);
        if (at >= 0.0 && ati > from && ati <= to && *out_gap < 0) *out_gap = ati;
        if (!*out_from_start && at >= 0.0 && ati <= from) {
          const char *gs = pj_member(obj, p, "sets");
          if (gs) {
            gs = pj_ws(gs, p);
            if (gs + 1 < p && *gs == '[' && *pj_ws(gs + 1, p) != ']') *out_from_start = 1;
          }
        }
      }
    }
  }
  free(text);
}

static void proof_eval_version(
  const char *game_dir,
  const char *lang_id,
  const char *lang_label,
  const char *ver_prefix,
  int is_other_lang,
  proof_functions *fns,
  int has_code_map,
  const raw_part_spec *specs,
  uint32_t spec_count,
  dp_proof_version *out_v,
  size_t *out_stops,
  size_t *out_unnamed,
  double *out_raw_gameplay
) {
  memset(out_v, 0, sizeof *out_v);
  copy_str(out_v->language, sizeof out_v->language, lang_id);
  copy_str(out_v->label, sizeof out_v->label, lang_label);
  out_v->ported = -1;
  out_v->gameplay = -1;

  char *path = (char *)malloc(DP_CATALOG_PATH_MAX);
  if (!path) return;
  char file[48];
  snprintf(file, sizeof file, "%sport-map.json", ver_prefix);
  if (proof_path(path, game_dir, file)) {
    out_v->has_port_map = is_regular_file(path);
    if (has_code_map) out_v->ported = proof_ported(fns, path, out_stops, out_unnamed);
  }

  snprintf(file, sizeof file, "%sprogress.json", ver_prefix);
  size_t plen = 0u;
  char *ptext = proof_path(path, game_dir, file) ? proof_file(path, &plen) : NULL;
  free(path);

  double gp_raw = -1.0;
  const char *recs_obj = NULL;
  const char *pend = ptext ? (ptext + plen) : NULL;
  if (ptext) {
    double played = pj_number(pj_member(pj_member(ptext, pend, "played"), pend, "percent"), pend, -1.0);
    double content = pj_number(pj_member(pj_member(ptext, pend, "content"), pend, "percent"), pend, -1.0);
    if (played >= 0.0) gp_raw = (content >= 0.0 && content < played) ? content : played;
    recs_obj = pj_member(ptext, pend, "recordings");
  }
  if (out_raw_gameplay) *out_raw_gameplay = gp_raw;

  if (specs && spec_count > 0u) {
    out_v->has_recordings = 1;
    out_v->total_parts = spec_count;
    dp_proof_part *parts = (dp_proof_part *)calloc(spec_count, sizeof *parts);
    if (parts) {
      uint32_t proven_n = 0u;
      for (uint32_t i = 0u; i < spec_count; i++) {
        const raw_part_spec *sp = &specs[i];
        dp_proof_part *dp = &parts[i];
        copy_str(dp->name, sizeof dp->name, sp->name);
        if (!sp->recording[0] || !sp->has_frames) continue;
        const char *robj = recs_obj ? pj_member(recs_obj, pend, sp->recording) : NULL;
        if (!robj) {
          (void)is_other_lang;
          continue;
        }
        const char *rend = robj;
        if (!pj_skip(&rend, pend)) continue;
        copy_str(dp->recording, sizeof dp->recording, sp->recording);
        dp->from_frame = sp->from_frame;
        dp->to_frame = sp->to_frame;

        int diff = proof_find_diff(pj_member(robj, rend, "differs"), rend, sp->from_frame, sp->to_frame);
        int gap = -1, from_start = 0;
        proof_check_recording_file(game_dir, sp->recording, sp->from_frame, sp->to_frame, &gap, &from_start);
        int unreached = (sp->reaches[0] && !proof_is_reached(robj, rend, sp->reaches, sp->from_frame, sp->to_frame)) ? 1 : 0;

        if (diff < 0 && gap < 0 && !unreached) {
          dp->proven = 1;
          proven_n++;
          if (from_start) {
            copy_str(dp->note, sizeof dp->note, "Proven from a start point, not yet from power-on");
          }
        } else {
          dp->proven = 0;
          if (diff >= 0) {
            snprintf(dp->note, sizeof dp->note, "Frames %d to %d of %s, frame %d differs",
                     sp->from_frame, sp->to_frame, sp->recording, diff);
          } else if (gap >= 0) {
            snprintf(dp->note, sizeof dp->note, "Frames %d to %d of %s, the Dreamport lacks frames before %d",
                     sp->from_frame, sp->to_frame, sp->recording, gap);
          } else {
            snprintf(dp->note, sizeof dp->note, "Frames %d to %d of %s, where the original doesn't get to %s",
                     sp->from_frame, sp->to_frame, sp->recording, sp->reaches);
          }
        }
      }
      out_v->parts = parts;
      out_v->part_count = spec_count;
      out_v->proven_parts = proven_n;
    }
    if (gp_raw >= 0.0) {
      out_v->gameplay = (int)(gp_raw * 100.0 + 0.5);
    } else if (out_v->total_parts > 0u) {
      out_v->gameplay = (int)((double)out_v->proven_parts / (double)out_v->total_parts * 10000.0 + 0.5);
    }
  } else if (gp_raw >= 0.0) {
    out_v->gameplay = (int)(gp_raw * 100.0 + 0.5);
  }
  free(ptext);
}

void dp_proof_free(dp_proof *out) {
  if (!out) return;
  for (uint32_t i = 0u; i < out->version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
    free(out->versions[i].parts);
    out->versions[i].parts = NULL;
    out->versions[i].part_count = 0u;
  }
  out->version_count = 0u;
}

void dp_proof_format_percent(int hundredths, int lowercase_unmeasured, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  if (hundredths < 0) {
    snprintf(out, out_size, "%s", lowercase_unmeasured ? "not measured yet" : "Not measured yet");
  } else if (hundredths > 0 && hundredths < 100) {
    snprintf(out, out_size, "<1%%");
  } else if (hundredths > 9900 && hundredths < 10000) {
    snprintf(out, out_size, "99%%");
  } else {
    snprintf(out, out_size, "%d%%", (hundredths + 50) / 100);
  }
}

const char *dp_kit_display_name(const char *kit_id) {
  if (!kit_id || !kit_id[0]) return "";
  if (ci_eq(kit_id, "gba")) return "Game Boy Advance kit";
  if (ci_eq(kit_id, "nes")) return "NES kit";
  if (ci_eq(kit_id, "snes")) return "Super Nintendo kit";
  if (ci_eq(kit_id, "gb")) return "Game Boy kit";
  if (ci_eq(kit_id, "gbc")) return "Game Boy Color kit";
  if (ci_eq(kit_id, "n64")) return "Nintendo 64 kit";
  if (ci_eq(kit_id, "ps1")) return "PlayStation kit";
  if (ci_eq(kit_id, "ps2")) return "PlayStation 2 kit";
  if (ci_eq(kit_id, "nds")) return "Nintendo DS kit";
  if (ci_eq(kit_id, "genesis")) return "Sega Genesis kit";
  return kit_id;
}

int dp_proof_read(const char *game_dir, dp_proof *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  out->gameplay = -1;
  if (!game_dir || !game_dir[0]) return 0;

  char *path = (char *)malloc(DP_CATALOG_PATH_MAX);
  if (!path) return 0;
  /* without the copy it is measured on, a game has no proof */
  if (!proof_path(path, game_dir, "proof/original.json") || !is_regular_file(path)) {
    free(path);
    return 0;
  }
  out->found = 1;

  /* the versions with numbers of their own: C first (playOrder), then JavaScript */
  int js = (proof_path(path, game_dir, "proof/progress.json") && is_regular_file(path)) ||
           (proof_path(path, game_dir, "proof/port-map.json") && is_regular_file(path));
  int c = (proof_path(path, game_dir, "c/proof/progress.json") && is_regular_file(path)) ||
          (proof_path(path, game_dir, "c/proof/port-map.json") && is_regular_file(path));

  proof_functions fns;
  memset(&fns, 0, sizeof fns);
  size_t len = 0u;
  char *map = proof_path(path, game_dir, "proof/code-map.json") ? proof_file(path, &len) : NULL;
  int has_map = map ? 1 : 0;
  if (map) {
    (void)pj_rows(pj_member(map, map + len, "functions"), map + len, proof_add_function, &fns);
    free(map);
    if (fns.count > 1u) qsort(fns.list, fns.count, sizeof *fns.list, proof_by_address);
  }

  uint32_t spec_count = 0u;
  raw_part_spec *specs = proof_path(path, game_dir, "proof/parts.json")
    ? proof_parse_parts(path, &spec_count)
    : NULL;

  size_t main_stops = 0u, main_unnamed = 0u;
  int main_ported = 0;
  double main_gp = -1.0;

  /* Build versions in playOrder: C first when present, then JavaScript */
  if (c || !js) {
    size_t st = 0u, un = 0u;
    double gp = -1.0;
    dp_proof_version *v = &out->versions[out->version_count++];
    proof_eval_version(game_dir, "c", "C", "c/proof/", js ? 1 : 0, &fns, has_map, specs, spec_count, v, &st, &un, &gp);
    if (!js) {
      main_ported = v->ported > 0 ? v->ported : 0;
      main_stops = st;
      main_unnamed = un;
      main_gp = gp;
    }
  }
  if (js) {
    size_t st = 0u, un = 0u;
    double gp = -1.0;
    dp_proof_version *v = &out->versions[out->version_count++];
    proof_eval_version(game_dir, "js", "JavaScript", "proof/", 0, &fns, has_map, specs, spec_count, v, &st, &un, &gp);
    main_ported = v->ported > 0 ? v->ported : 0;
    main_stops = st;
    main_unnamed = un;
    main_gp = gp;
  }

  if (out->version_count > 0u) {
    out->ported = out->versions[0].ported >= 0 ? out->versions[0].ported : 0;
    out->gameplay = out->versions[0].gameplay;
    out->proven_parts = out->versions[0].proven_parts;
    out->total_parts = out->versions[0].total_parts;
  }
  /* A proof this cannot read all of, such as one measured by parts, or with saves that differ, is never taken as done. */
  out->done = has_map && main_ported == 10000 && main_stops == 0u && main_unnamed == 0u && main_gp == 100.0;

  free(specs);
  free(fns.list);
  free(path);
  return 1;
}

static int valid_game_id(const char *game_id) {
  if (!game_id || !game_id[0]) return 0;
  if (strstr(game_id, "..") != NULL) return 0;
  if (strchr(game_id, '/') != NULL || strchr(game_id, '\\') != NULL) return 0;
  return 1;
}

static void dir_of_path(const char *path, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (!path) return;
  const char *s1 = strrchr(path, '/');
  const char *s2 = strrchr(path, '\\');
  const char *sep = (!s1 || (s2 && s2 > s1)) ? s2 : s1;
  if (!sep) return;
  size_t len = (size_t)(sep - path);
  if (len == 0u) len = 1u;
  if (len >= out_size) len = out_size - 1u;
  memcpy(out, path, len);
  out[len] = '\0';
}

int dp_catalog_find_entry(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  char *out_path,
  size_t out_size
) {
  if (out_path && out_size > 0u) out_path[0] = '\0';
  if (!valid_game_id(game_id) || !out_path || out_size == 0u) return 0;

  char mod_dir[DP_CATALOG_PATH_MAX];
  dir_of_path(module_path, mod_dir, sizeof mod_dir);

  char cand[DP_CATALOG_PATH_MAX];
  if (mod_dir[0]) {
    if (snprintf(cand, sizeof cand, "%s/%s.entry.md", mod_dir, game_id) < (int)sizeof cand && is_regular_file(cand)) {
      copy_str(out_path, out_size, cand);
      return 1;
    }
  }
  if (entries_dir && entries_dir[0]) {
    if (snprintf(cand, sizeof cand, "%s/%s/entry.md", entries_dir, game_id) < (int)sizeof cand && is_regular_file(cand)) {
      copy_str(out_path, out_size, cand);
      return 1;
    }
    if (snprintf(cand, sizeof cand, "%s/%s.entry.md", entries_dir, game_id) < (int)sizeof cand && is_regular_file(cand)) {
      copy_str(out_path, out_size, cand);
      return 1;
    }
  }
  if (snprintf(cand, sizeof cand, "games/%s/entry.md", game_id) < (int)sizeof cand && is_regular_file(cand)) {
    copy_str(out_path, out_size, cand);
    return 1;
  }
  return 0;
}

void dp_catalog_init(dp_catalog *cat) {
  if (!cat) return;
  memset(cat, 0, sizeof *cat);
}

void dp_catalog_free(dp_catalog *cat) {
  if (!cat) return;
  if (cat->games) {
    for (uint32_t i = 0u; i < cat->count; i++) {
      dp_media_clip_free(&cat->games[i].preview);
      free(cat->games[i].achievements);
      free(cat->games[i].module_achievements);
      free(cat->games[i].session_copies);
      free(cat->games[i].body);
      for (uint32_t v = 0u; v < cat->games[i].version_count && v < DP_PROOF_MAX_VERSIONS; v++) {
        free(cat->games[i].versions[v].parts);
      }
    }
    free(cat->games);
  }
  if (cat->warnings) {
    for (uint32_t i = 0u; i < cat->warning_count; i++) free(cat->warnings[i]);
    free(cat->warnings);
  }
  memset(cat, 0, sizeof *cat);
}

void dp_catalog_set_media_dir(dp_catalog *cat, const char *media_dir) {
  if (!cat) return;
  copy_str(cat->media_dir, sizeof cat->media_dir, media_dir ? media_dir : "");
}

static void add_warning(dp_catalog *cat, const char *msg) {
  if (!cat || !msg || !msg[0]) return;
  if (cat->warning_count == cat->warning_capacity) {
    uint32_t new_cap = cat->warning_capacity ? cat->warning_capacity * 2u : 16u;
    char **grown = (char **)realloc(cat->warnings, (size_t)new_cap * sizeof(char *));
    if (!grown) return;
    cat->warnings = grown;
    cat->warning_capacity = new_cap;
  }
  size_t len = strlen(msg);
  char *cp = (char *)malloc(len + 1u);
  if (!cp) return;
  memcpy(cp, msg, len + 1u);
  cat->warnings[cat->warning_count++] = cp;
}

static dp_catalog_game *append_game(dp_catalog *cat) {
  if (!cat) return NULL;
  if (cat->count == cat->capacity) {
    uint32_t new_cap = cat->capacity ? cat->capacity * 2u : 16u;
    dp_catalog_game *grown = (dp_catalog_game *)realloc(cat->games, (size_t)new_cap * sizeof(dp_catalog_game));
    if (!grown) return NULL;
    cat->games = grown;
    cat->capacity = new_cap;
  }
  dp_catalog_game *g = &cat->games[cat->count++];
  memset(g, 0, sizeof *g);
  return g;
}

static int has_game_id(const dp_catalog *cat, const char *game_id) {
  if (!cat || !game_id || !game_id[0]) return 0;
  for (uint32_t i = 0u; i < cat->count; i++) {
    if (strcmp(cat->games[i].game_id, game_id) == 0) return 1;
  }
  return 0;
}

static const dp_entry_extra *find_matching_entry_extra(const dp_entry_meta *entry, const dp_extra_desc *ex) {
  if (!entry || !entry->has_frontmatter || !ex) return NULL;
  for (uint32_t i = 0u; i < entry->extra_count; i++) {
    const dp_entry_extra *ee = &entry->extras[i];
    if (ex->name && ex->name[0] && ci_eq(ee->name, ex->name)) return ee;
    char slug[128];
    slugify_ascii(ee->name, slug, sizeof slug);
    if (ex->id && ex->id[0] && slug[0] && ci_eq(slug, ex->id)) return ee;
  }
  return NULL;
}

void dp_catalog_sync_game_from_copies(
  dp_catalog_game *game,
  const dp_copies_state *copies,
  const dp_profile *profile
) {
  if (!game || !copies) return;
  game->copies_ready = dp_copies_ready(copies);

  game->missing_copies[0] = '\0';
  for (uint32_t i = 0u; i < copies->slot_count; i++) {
    const dp_copy_slot_state *s = &copies->slots[i];
    if (s->required && !s->ready) {
      if (game->missing_copies[0]) append_text_bounded(game->missing_copies, sizeof game->missing_copies, ", ");
      append_text_bounded(game->missing_copies, sizeof game->missing_copies, s->label);
    }
  }

  dp_copies_disabled_extras_summary(copies, NULL, game->disabled_extras, sizeof game->disabled_extras);

  free(game->session_copies);
  game->session_copies = NULL;
  game->session_copy_count = 0u;
  uint32_t ready_n = 0u;
  for (uint32_t i = 0u; i < copies->slot_count; i++) {
    if (copies->slots[i].ready && copies->slots[i].path[0]) ready_n++;
  }
  if (ready_n > 0u) {
    game->session_copies = (dp_session_copy *)calloc(ready_n, sizeof *game->session_copies);
    if (game->session_copies) {
      uint32_t out_i = 0u;
      for (uint32_t i = 0u; i < copies->slot_count && out_i < ready_n; i++) {
        const dp_copy_slot_state *s = &copies->slots[i];
        if (!s->ready || !s->path[0]) continue;
        copy_str(game->session_copies[out_i].slot_id, sizeof game->session_copies[out_i].slot_id, s->id);
        copy_str(game->session_copies[out_i].path, sizeof game->session_copies[out_i].path, s->path);
        out_i++;
      }
      game->session_copy_count = out_i;
    }
  }

  uint32_t lim = game->extra_count < copies->extra_count ? game->extra_count : copies->extra_count;
  dp_game_config gcfg;
  int have_gcfg = 0;
  if (profile && profile->dir[0]) {
    dp_game_config_init(&gcfg, game->game_id);
    have_gcfg = dp_profile_load_game_config(profile, game->game_id, &gcfg, NULL, 0u);
  }
  for (uint32_t i = 0u; i < lim; i++) {
    dp_catalog_extra *ce = &game->extras[i];
    ce->available = dp_copies_extra_available(copies, i);
    int enabled = copies->extra_enabled[i] ? 1 : 0;
    if (profile) {
      int stored = 0;
      if (dp_profile_resolve_game_extra(profile, have_gcfg ? &gcfg : NULL, game->game_id, ce->id, &stored)) {
        enabled = stored ? 1 : 0;
      }
    }
    ce->enabled = ce->available ? enabled : 0;
    if (!ce->needs_copy_label[0] && ce->needs_copy[0]) {
      int sidx = dp_copies_find_slot(copies, ce->needs_copy);
      copy_str(
        ce->needs_copy_label,
        sizeof ce->needs_copy_label,
        sidx >= 0 ? copies->slots[sidx].label : ce->needs_copy
      );
    }
  }
  if (have_gcfg) dp_game_config_free(&gcfg);
}

int dp_catalog_toggle_extra(
  dp_catalog_game *game,
  uint32_t extra_index,
  dp_profile *profile,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!game || extra_index >= game->extra_count) {
    if (err && err_size > 0u) copy_str(err, err_size, "Unknown game extra.");
    return 0;
  }
  dp_catalog_extra *ce = &game->extras[extra_index];
  if (!ce->available) {
    if (err && err_size > 0u) {
      if (ce->needs_copy_label[0]) {
        snprintf(err, err_size, "%s needs %s.", ce->name, ce->needs_copy_label);
      } else {
        snprintf(err, err_size, "%s is locked until its optional copy is attached.", ce->name);
      }
    }
    return 0;
  }

  ce->enabled = !ce->enabled;
  if (profile) {
    int global_ok = dp_profile_set_extra(&profile->settings, game->game_id, ce->id, ce->enabled);
    if (global_ok) {
      if (!dp_profile_save_settings(profile, err, err_size)) return 0;
    }
    /* Update unlimited per-game config when global cap is reached or a per-game config already exists. */
    char *gcfg_path = (char *)malloc(DP_PROFILE_PATH_MAX);
    int gcfg_exists = gcfg_path &&
                      dp_profile_game_config_path(profile, game->game_id, gcfg_path, DP_PROFILE_PATH_MAX) &&
                      is_regular_file(gcfg_path);
    free(gcfg_path);
    if (!global_ok || gcfg_exists) {
      dp_game_config gcfg;
      dp_game_config_init(&gcfg, game->game_id);
      int ok = dp_profile_load_game_config(profile, game->game_id, &gcfg, err, err_size) &&
               dp_game_config_set_extra(&gcfg, ce->id, ce->enabled) &&
               dp_profile_save_game_config(profile, &gcfg, err, err_size);
      dp_game_config_free(&gcfg);
      if (!ok) return 0;
    }
  }
  return 1;
}

static int pj_bool(const char *p, const char *end, int none) {
  if (!p) return none;
  p = pj_ws(p, end);
  if (p + 4 <= end && memcmp(p, "true", 4) == 0) return 1;
  if (p + 5 <= end && memcmp(p, "false", 5) == 0) return 0;
  return none;
}

static int dp_proof_read_snapshot(const char *path, dp_proof *out) {
  if (!path || !out) return 0;
  memset(out, 0, sizeof *out);
  out->gameplay = -1;
  size_t len = 0u;
  char *text = proof_file(path, &len);
  if (!text) return 0;
  const char *end = text + len;

  int ver = (int)pj_number(pj_member(text, end, "version"), end, 0.0);
  if (ver != 1) {
    free(text);
    return 0;
  }
  out->found = 1;
  out->ported = (int)pj_number(pj_member(text, end, "ported"), end, 0.0);
  out->gameplay = (int)pj_number(pj_member(text, end, "gameplay"), end, -1.0);
  out->proven_parts = (uint32_t)pj_number(pj_member(text, end, "proven_parts"), end, 0.0);
  out->total_parts = (uint32_t)pj_number(pj_member(text, end, "total_parts"), end, 0.0);
  out->done = pj_bool(pj_member(text, end, "done"), end, 0);

  const char *vers = pj_member(text, end, "versions");
  if (vers) {
    const char *p = pj_ws(vers, end);
    if (p < end && *p == '[') {
      p++;
      while (out->version_count < DP_PROOF_MAX_VERSIONS) {
        p = pj_ws(p, end);
        if (p >= end || *p == ']') break;
        if (*p == ',') { p++; continue; }
        const char *vobj = p;
        if (!pj_skip(&p, end)) break;
        dp_proof_version *v = &out->versions[out->version_count];
        memset(v, 0, sizeof *v);
        const char *lp = pj_member(vobj, p, "language");
        if (lp) (void)pj_string(&lp, p, v->language, sizeof v->language);
        const char *lbp = pj_member(vobj, p, "label");
        if (lbp) (void)pj_string(&lbp, p, v->label, sizeof v->label);
        v->ported = (int)pj_number(pj_member(vobj, p, "ported"), p, -1.0);
        v->gameplay = (int)pj_number(pj_member(vobj, p, "gameplay"), p, -1.0);
        v->has_port_map = pj_bool(pj_member(vobj, p, "has_port_map"), p, 0);
        v->has_recordings = pj_bool(pj_member(vobj, p, "has_recordings"), p, 0);
        v->proven_parts = (uint32_t)pj_number(pj_member(vobj, p, "proven_parts"), p, 0.0);
        v->total_parts = (uint32_t)pj_number(pj_member(vobj, p, "total_parts"), p, 0.0);

        const char *parts_arr = pj_member(vobj, p, "parts");
        if (parts_arr) {
          const char *pa = pj_ws(parts_arr, p);
          if (pa < p && *pa == '[') {
            uint32_t cap = 0u;
            const char *cnt_p = pa + 1;
            while (cnt_p < p) {
              cnt_p = pj_ws(cnt_p, p);
              if (cnt_p >= p || *cnt_p == ']') break;
              if (*cnt_p == ',') { cnt_p++; continue; }
              if (!pj_skip(&cnt_p, p)) break;
              cap++;
            }
            if (cap > 0u) {
              v->parts = (dp_proof_part *)calloc(cap, sizeof *v->parts);
              if (v->parts) {
                const char *pp2 = pa + 1;
                while (v->part_count < cap) {
                  pp2 = pj_ws(pp2, p);
                  if (pp2 >= p || *pp2 == ']') break;
                  if (*pp2 == ',') { pp2++; continue; }
                  const char *pobj = pp2;
                  if (!pj_skip(&pp2, p)) break;
                  dp_proof_part *pt = &v->parts[v->part_count++];
                  const char *np = pj_member(pobj, pp2, "name");
                  if (np) (void)pj_string(&np, pp2, pt->name, sizeof pt->name);
                  const char *rp = pj_member(pobj, pp2, "recording");
                  if (rp) (void)pj_string(&rp, pp2, pt->recording, sizeof pt->recording);
                  const char *ntp = pj_member(pobj, pp2, "note");
                  if (ntp) (void)pj_string(&ntp, pp2, pt->note, sizeof pt->note);
                  pt->proven = pj_bool(pj_member(pobj, pp2, "proven"), pp2, 0);
                  pt->from_frame = (int)pj_number(pj_member(pobj, pp2, "from_frame"), pp2, -1.0);
                  pt->to_frame = (int)pj_number(pj_member(pobj, pp2, "to_frame"), pp2, -1.0);
                }
              }
            }
          }
        }
        out->version_count++;
      }
    }
  }

  free(text);
  return 1;
}

/* Under this much of its code ported, in hundredths of a percent, a Dreamport is early (PORTED_ENOUGH, #2038). */
#define DP_PORTED_ENOUGH 5000

/* What a game's proof says of it, where its entry is in the game's own folder, games/<game>/entry.md, or a
 * compact snapshot <game>.proof.json kept beside <game>.entry.md in a downloaded modules folder. */
static void apply_proof(dp_catalog_game *g, const dp_entry_meta *entry, const char *entry_path) {
  g->ported = -1;
  g->gameplay = -1;
  if (!entry_path) return;
  size_t len = strlen(entry_path);
  dp_proof proof;
  int have = 0;
  if (len >= 9u && (strcmp(entry_path + len - 9u, "/entry.md") == 0 || strcmp(entry_path + len - 9u, "\\entry.md") == 0)) {
    char *dir = (char *)malloc(len + 1u);
    if (!dir) return;
    memcpy(dir, entry_path, len - 9u);
    dir[len - 9u] = '\0';
    have = dp_proof_read(dir, &proof);
    free(dir);
  } else if (len > 9u && strcmp(entry_path + len - 9u, ".entry.md") == 0) {
    size_t stem = len - 9u;
    char *snap = (char *)malloc(stem + 16u);
    if (!snap) return;
    memcpy(snap, entry_path, stem);
    memcpy(snap + stem, ".proof.json", 12u);
    if (is_regular_file(snap)) {
      have = dp_proof_read_snapshot(snap, &proof);
    }
    free(snap);
  }
  if (have) {
    g->has_proof = 1;
    g->ported = proof.ported;
    g->gameplay = proof.gameplay;
    g->proven_parts = proof.proven_parts;
    g->total_parts = proof.total_parts;
    g->is_early = proof.ported < DP_PORTED_ENOUGH;
    g->is_making = entry->has_screen && !proof.done;
    g->version_count = proof.version_count;
    for (uint32_t i = 0u; i < proof.version_count && i < DP_PROOF_MAX_VERSIONS; i++) {
      g->versions[i] = proof.versions[i];
      proof.versions[i].parts = NULL; /* ownership transferred to g->versions[i] */
    }
    dp_proof_free(&proof);
  }
}

static void apply_game_history_and_save(
  dp_catalog_game *g,
  const dp_profile *profile,
  const dp_history_store *history
) {
  if (!g) return;
  g->last_played_ms = 0u;
  g->play_time_sec = 0u;
  g->launches = 0u;
  g->favorite = 0;
  g->has_save = 0;
  if (history) {
    const dp_history_entry *he = dp_profile_get_history(history, g->game_id);
    if (he) {
      g->last_played_ms = he->last_played_ms;
      g->play_time_sec = he->play_time_sec;
      g->launches = he->launches;
      g->favorite = he->favorite ? 1 : 0;
    }
  }
  if (profile && profile->saves_dir[0]) {
    char *spath = (char *)malloc(DP_PROFILE_PATH_MAX);
    if (spath) {
      if (dp_profile_save_path(profile, g->game_id, spath, DP_PROFILE_PATH_MAX) &&
          is_regular_file(spath)) {
        g->has_save = 1;
      }
      free(spath);
    }
  }
}

void dp_catalog_sync_history(
  dp_catalog *cat,
  const dp_profile *profile,
  const dp_history_store *history
) {
  if (!cat) return;
  dp_history_store loaded;
  const dp_history_store *use_hist = history;
  int own_hist = 0;
  if (!use_hist && profile) {
    dp_history_store_init(&loaded);
    if (dp_profile_load_history(profile, &loaded, NULL, 0u)) {
      use_hist = &loaded;
    }
    own_hist = 1;
  }
  for (uint32_t i = 0u; i < cat->count; i++) {
    apply_game_history_and_save(&cat->games[i], profile, use_hist);
  }
  if (own_hist) dp_history_store_free(&loaded);
}

static dp_catalog_game *inspect_module_file(
  dp_catalog *cat,
  const char *mod_path,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path,
  const dp_history_store *history
) {
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(mod_path, &mod, err, sizeof err)) {
    add_warning(cat, err);
    return NULL;
  }

  const dp_module_info *info = mod.api->info ? mod.api->info() : NULL;
  if (!info || !info->game_id || !info->game_id[0]) {
    char *w = (char *)malloc(DP_CATALOG_PATH_MAX + 64u);
    if (w) {
      snprintf(w, DP_CATALOG_PATH_MAX + 64u, "Skipping module with missing game_id: %s", mod_path);
      add_warning(cat, w);
      free(w);
    }
    dp_loader_close(&mod);
    return NULL;
  }

  if (has_game_id(cat, info->game_id)) {
    dp_loader_close(&mod);
    return NULL;
  }

  dp_entry_meta *entry = (dp_entry_meta *)calloc(1u, sizeof *entry);
  char *epath = (char *)calloc(1u, DP_CATALOG_PATH_MAX);
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  if (!entry || !epath || !copies) {
    free(copies);
    free(epath);
    free(entry);
    dp_loader_close(&mod);
    return NULL;
  }
  int found_entry = dp_catalog_find_entry(info->game_id, mod_path, entries_dir, epath, DP_CATALOG_PATH_MAX);
  if (found_entry) {
    (void)dp_entry_load_file(epath, entry);
  }

  const char *store = (copies_store_path && copies_store_path[0])
    ? copies_store_path
    : ((profile && profile->copies_path[0]) ? profile->copies_path : NULL);
  dp_copies_init(copies, info, store);
  (void)dp_copies_load_remembered(copies, err, sizeof err);
  if (profile) dp_profile_apply_extras(profile, copies);

  dp_catalog_game *g = append_game(cat);
  if (!g) {
    free(copies);
    free(epath);
    free(entry);
    dp_loader_close(&mod);
    return NULL;
  }

  copy_str(g->game_id, sizeof g->game_id, info->game_id);
  copy_str(g->console_id, sizeof g->console_id, info->console_id);
  copy_str(g->module_path, sizeof g->module_path, mod_path);
  if (found_entry && entry->has_frontmatter) {
    g->has_entry = 1;
    g->is_early = entry->is_early ? 1 : 0;
    copy_str(g->entry_path, sizeof g->entry_path, epath);
  }
  apply_proof(g, entry, found_entry ? epath : NULL);
  (void)dp_media_load_clip(
    g->game_id, mod_path, entries_dir, cat->media_dir[0] ? cat->media_dir : NULL, &g->preview
  );

  copy_str(g->title, sizeof g->title,
           (entry->title[0]) ? entry->title : (info->title && info->title[0] ? info->title : info->game_id));
  copy_str(g->platform, sizeof g->platform,
           (entry->platform[0]) ? entry->platform : (info->console_name && info->console_name[0] ? info->console_name : info->console_id));
  copy_str(g->year, sizeof g->year, entry->year);
  copy_str(g->developer, sizeof g->developer, entry->developer);
  copy_str(g->publisher, sizeof g->publisher, entry->publisher);
  copy_str(g->summary, sizeof g->summary, entry->summary);
  copy_str(g->lead, sizeof g->lead, entry->lead);
  copy_str(g->kit, sizeof g->kit, entry->kit);
  copy_str(g->kit_name, sizeof g->kit_name, dp_kit_display_name(entry->kit));
  copy_str(g->preview_url, sizeof g->preview_url, entry->preview);
  media_name(entry->clip, g->clip, sizeof g->clip);
  media_name(entry->still, g->still, sizeof g->still);
  g->issue = entry->issue;
  g->fact_count = entry->fact_count > DP_ENTRY_MAX_FACTS ? DP_ENTRY_MAX_FACTS : entry->fact_count;
  for (uint32_t i = 0u; i < g->fact_count; i++) g->facts[i] = entry->facts[i];
  g->source_count = entry->source_count > DP_ENTRY_MAX_SOURCES ? DP_ENTRY_MAX_SOURCES : entry->source_count;
  for (uint32_t i = 0u; i < g->source_count; i++) g->sources[i] = entry->sources[i];
  if (entry->body[0]) {
    size_t blen = strlen(entry->body);
    g->body = (char *)malloc(blen + 1u);
    if (g->body) memcpy(g->body, entry->body, blen + 1u);
  }
  if (entry->needs[0]) {
    copy_str(g->needs, sizeof g->needs, entry->needs);
  } else if (info->copy_count > 0u && info->copies && info->copies[0].label) {
    copy_str(g->needs, sizeof g->needs, info->copies[0].label);
  }
  g->controls = entry->controls;
  if (entry->own_copy_confirm[0]) {
    copy_str(g->own_copy_confirm, sizeof g->own_copy_confirm, entry->own_copy_confirm);
  } else {
    snprintf(g->own_copy_confirm, sizeof g->own_copy_confirm, "I own this game");
  }
  if (entry->has_glow) {
    g->glow_rgba = entry->glow_rgba;
    g->has_glow = 1;
  }

  g->screen_width = info->screen_width;
  g->screen_height = info->screen_height;
  g->copy_count = info->copy_count;

  /* Strictly expose ONLY the extras declared by the C module ABI (never JS-only extras). */
  uint32_t ecount = info->extra_count;
  if (ecount > DP_CATALOG_MAX_EXTRAS) ecount = DP_CATALOG_MAX_EXTRAS;
  g->extra_count = info->extras ? ecount : 0u;
  for (uint32_t i = 0u; i < g->extra_count; i++) {
    const dp_extra_desc *ex = &info->extras[i];
    dp_catalog_extra *ce = &g->extras[i];
    copy_str(ce->id, sizeof ce->id, ex->id);
    copy_str(ce->name, sizeof ce->name, (ex->name && ex->name[0]) ? ex->name : ex->id);
    const dp_entry_extra *match = find_matching_entry_extra(entry, ex);
    if (ex->description && ex->description[0]) {
      copy_str(ce->description, sizeof ce->description, ex->description);
    } else if (match && match->text[0]) {
      copy_str(ce->description, sizeof ce->description, match->text);
    }
    if (match) {
      copy_str(ce->needs, sizeof ce->needs, match->needs);
      copy_str(ce->icon, sizeof ce->icon, match->icon);
    }
    /* the site's tab: the extra's own capture, or the game's (`extra.screen ?? screen` in InspectCard.astro) */
    if (match && match->clip[0]) {
      media_name(match->clip, ce->clip, sizeof ce->clip);
      media_name(match->still, ce->still, sizeof ce->still);
    } else {
      copy_str(ce->clip, sizeof ce->clip, g->clip);
      copy_str(ce->still, sizeof ce->still, g->still);
    }
    copy_str(ce->needs_copy, sizeof ce->needs_copy, ex->needs_copy);
    ce->default_on = ex->default_on ? 1 : 0;
  }
  free(epath);
  free(entry);

  uint32_t acount = info->achievements ? info->achievement_count : 0u;
  if (acount > DP_ACHIEVEMENTS_MAX_PER_GAME) acount = DP_ACHIEVEMENTS_MAX_PER_GAME;
  if (acount > 0u) {
    g->achievements = (dp_catalog_achievement *)calloc(acount, sizeof *g->achievements);
    g->module_achievements = (dp_achievement_desc *)calloc(acount, sizeof *g->module_achievements);
    if (g->achievements && g->module_achievements) {
      g->achievement_count = acount;
      for (uint32_t i = 0u; i < acount; i++) {
        const dp_achievement_desc *src = &info->achievements[i];
        dp_catalog_achievement *dst = &g->achievements[i];
        copy_str(dst->id, sizeof dst->id, src->id);
        copy_str(dst->title, sizeof dst->title, (src->title && src->title[0]) ? src->title : src->id);
        copy_str(dst->description, sizeof dst->description, src->description);
        dst->beaten = src->beaten ? 1 : 0;
        g->module_achievements[i].id = dst->id;
        g->module_achievements[i].title = dst->title;
        g->module_achievements[i].description = dst->description;
        g->module_achievements[i].beaten = dst->beaten;
      }
    } else {
      free(g->achievements);
      free(g->module_achievements);
      g->achievements = NULL;
      g->module_achievements = NULL;
      g->achievement_count = 0u;
    }
  }

  dp_catalog_sync_game_from_copies(g, copies, profile);
  apply_game_history_and_save(g, profile, history);
  free(copies);
  dp_loader_close(&mod);
  return g;
}

void dp_catalog_sync_achievements(dp_catalog *cat, const dp_achievements_store *store) {
  if (!cat) return;
  for (uint32_t gi = 0u; gi < cat->count; gi++) {
    dp_catalog_game *g = &cat->games[gi];
    if (g->achievement_count == 0u || !g->achievements || !g->module_achievements) {
      g->achievements_earned = 0u;
      g->achievement_status = DP_GAME_STATUS_NONE;
      continue;
    }
    uint32_t earned = 0u;
    for (uint32_t ai = 0u; ai < g->achievement_count; ai++) {
      int64_t ts = 0;
      if (store && dp_achievements_earned_at(store, g->game_id, g->achievements[ai].id, &ts)) {
        g->achievements[ai].earned = 1;
        g->achievements[ai].timestamp_ms = ts;
        earned++;
      } else {
        g->achievements[ai].earned = 0;
        g->achievements[ai].timestamp_ms = 0;
      }
    }
    g->achievements_earned = earned;
    g->achievement_status = store
      ? dp_achievements_game_status(store, g->game_id, g->module_achievements, g->achievement_count)
      : DP_GAME_STATUS_NONE;
  }
}

static int compare_names_ci(const void *a, const void *b) {
  const char *sa = *(const char *const *)a;
  const char *sb = *(const char *const *)b;
  return strcmp(sa, sb);
}

/* how long a title is without the word every one of them ends in, so that a game comes before its sequels (`named`) */
static size_t named_len(const char *title) {
  static const char WORD[] = " Dreamport";
  size_t len = strlen(title), word = sizeof WORD - 1u;
  return (len > word && strcmp(title + len - word, WORD) == 0) ? len - word : len;
}

/* The order of the site's row (Intl.Collator('en', { numeric: true, sensitivity: 'base' })): capitals count for nothing,
 * and digits in a row are read as one number, so 2 comes before 10. */
static int compare_names(const char *a, size_t alen, const char *b, size_t blen) {
  size_t i = 0u, j = 0u;
  while (i < alen && j < blen) {
    unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[j];
    if (isdigit(ca) && isdigit(cb)) {
      while (i < alen && a[i] == '0') i++;
      while (j < blen && b[j] == '0') j++;
      size_t si = i, sj = j;
      while (i < alen && isdigit((unsigned char)a[i])) i++;
      while (j < blen && isdigit((unsigned char)b[j])) j++;
      if (i - si != j - sj) return (i - si < j - sj) ? -1 : 1;
      int r = memcmp(a + si, b + sj, i - si);
      if (r != 0) return r < 0 ? -1 : 1;
      continue;
    }
    int la = tolower(ca), lb = tolower(cb);
    if (la != lb) return la < lb ? -1 : 1;
    i++;
    j++;
  }
  if (i < alen) return 1;
  if (j < blen) return -1;
  return 0;
}

int dp_catalog_compare_titles(const char *a, const char *b) {
  if (!a) a = "";
  if (!b) b = "";
  return compare_names(a, named_len(a), b, named_len(b));
}

static int compare_games_ci(const void *a, const void *b) {
  const dp_catalog_game *ga = (const dp_catalog_game *)a;
  const dp_catalog_game *gb = (const dp_catalog_game *)b;
  int r = dp_catalog_compare_titles(ga->title, gb->title);
  if (r != 0) return r;
  return strcmp(ga->game_id, gb->game_id);
}

static int scan_canceled(volatile int *cancel_flag) {
  if (!cancel_flag) return 0;
  atomic_thread_fence(memory_order_acquire);
  return *cancel_flag != 0 ? 1 : 0;
}

typedef struct mod_path_list {
  char **paths;
  uint32_t count;
  uint32_t cap;
} mod_path_list;

static void mod_path_list_free(mod_path_list *list) {
  if (!list) return;
  for (uint32_t i = 0u; i < list->count; i++) free(list->paths[i]);
  free(list->paths);
  list->paths = NULL;
  list->count = 0u;
  list->cap = 0u;
}

static int mod_path_list_push(mod_path_list *list, const char *path) {
  if (list->count == list->cap) {
    uint32_t ncap = list->cap ? list->cap * 2u : 16u;
    char **grown = (char **)realloc(list->paths, (size_t)ncap * sizeof(char *));
    if (!grown) return 0;
    list->paths = grown;
    list->cap = ncap;
  }
  size_t len = strlen(path);
  char *cp = (char *)malloc(len + 1u);
  if (!cp) return 0;
  memcpy(cp, path, len + 1u);
  list->paths[list->count++] = cp;
  return 1;
}

static void collect_dir_modules(const char *dir, mod_path_list *out_paths, volatile int *cancel_flag) {
  if (!dir || !dir[0] || scan_canceled(cancel_flag)) return;

  size_t cap = 16u;
  size_t cnt = 0u;
  char **names = (char **)calloc(cap, sizeof(char *));
  if (!names) return;

#ifdef _WIN32
  char *pattern = (char *)malloc(DP_CATALOG_PATH_MAX);
  if (!pattern || snprintf(pattern, DP_CATALOG_PATH_MAX, "%s/*", dir) >= (int)DP_CATALOG_PATH_MAX) {
    free(pattern);
    free(names);
    return;
  }
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pattern, &fd);
  free(pattern);
  if (h == INVALID_HANDLE_VALUE) {
    free(names);
    return;
  }
  do {
    if (scan_canceled(cancel_flag)) break;
    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
    if (!has_native_lib_ext(fd.cFileName)) continue;
    if (strncmp(fd.cFileName, "libSDL", 6) == 0 || strcmp(fd.cFileName, "libmain.so") == 0) continue;
    if (cnt == cap) {
      size_t ncap = cap * 2u;
      char **grown = (char **)realloc(names, ncap * sizeof(char *));
      if (!grown) break;
      names = grown;
      cap = ncap;
    }
    size_t len = strlen(fd.cFileName);
    char *cp = (char *)malloc(len + 1u);
    if (cp) {
      memcpy(cp, fd.cFileName, len + 1u);
      names[cnt++] = cp;
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
#else
  DIR *d = opendir(dir);
  if (!d) {
    free(names);
    return;
  }
  char *full = (char *)malloc(DP_CATALOG_PATH_MAX);
  struct dirent *ent = NULL;
  while (full && (ent = readdir(d)) != NULL) {
    if (scan_canceled(cancel_flag)) break;
    if (!has_native_lib_ext(ent->d_name)) continue;
    if (strncmp(ent->d_name, "libSDL", 6) == 0 || strcmp(ent->d_name, "libmain.so") == 0) continue;
    if (snprintf(full, DP_CATALOG_PATH_MAX, "%s/%s", dir, ent->d_name) >= (int)DP_CATALOG_PATH_MAX) continue;
    if (!is_regular_file(full)) continue;
    if (cnt == cap) {
      size_t ncap = cap * 2u;
      char **grown = (char **)realloc(names, ncap * sizeof(char *));
      if (!grown) break;
      names = grown;
      cap = ncap;
    }
    size_t len = strlen(ent->d_name);
    char *cp = (char *)malloc(len + 1u);
    if (cp) {
      memcpy(cp, ent->d_name, len + 1u);
      names[cnt++] = cp;
    }
  }
  free(full);
  closedir(d);
#endif

  if (cnt > 1u) qsort(names, cnt, sizeof(char *), compare_names_ci);
  char *joined = (char *)malloc(DP_CATALOG_PATH_MAX);
  for (size_t i = 0u; i < cnt; i++) {
    if (joined && !scan_canceled(cancel_flag) &&
        snprintf(joined, DP_CATALOG_PATH_MAX, "%s/%s", dir, names[i]) < (int)DP_CATALOG_PATH_MAX) {
      (void)mod_path_list_push(out_paths, joined);
    }
    free(names[i]);
  }
  free(joined);
  free(names);
}

int dp_catalog_scan_dirs_ex(
  dp_catalog *cat,
  const char *const *module_dirs,
  int dir_count,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path,
  volatile int *cancel_flag,
  dp_catalog_scan_progress_fn on_progress,
  void *progress_userdata
) {
  if (!cat) return 0;
  char *saved_media = (char *)malloc(DP_CATALOG_PATH_MAX);
  if (!saved_media) return 0;
  copy_str(saved_media, DP_CATALOG_PATH_MAX, cat->media_dir);
  dp_catalog_free(cat);
  dp_catalog_init(cat);
  copy_str(cat->media_dir, sizeof cat->media_dir, saved_media);
  free(saved_media);

  if (scan_canceled(cancel_flag)) return 0;

  mod_path_list found;
  memset(&found, 0, sizeof found);
  if (module_dirs && dir_count > 0) {
    for (int i = 0; i < dir_count; i++) {
      if (scan_canceled(cancel_flag)) {
        mod_path_list_free(&found);
        return 0;
      }
      collect_dir_modules(module_dirs[i], &found, cancel_flag);
    }
  }

  dp_history_store history;
  dp_history_store_init(&history);
  const dp_history_store *hist_ptr = NULL;
  if (profile && dp_profile_load_history(profile, &history, NULL, 0u)) {
    hist_ptr = &history;
  }

  if (on_progress && !scan_canceled(cancel_flag)) {
    on_progress(0u, found.count, NULL, progress_userdata);
  }

  int canceled = 0;
  for (uint32_t i = 0u; i < found.count; i++) {
    if (scan_canceled(cancel_flag)) {
      canceled = 1;
      break;
    }
    dp_catalog_game *added = inspect_module_file(cat, found.paths[i], entries_dir, profile, copies_store_path, hist_ptr);
    if (on_progress) {
      on_progress(i + 1u, found.count, added, progress_userdata);
    }
  }

  dp_history_store_free(&history);
  mod_path_list_free(&found);

  if (cat->count > 1u) {
    qsort(cat->games, cat->count, sizeof(dp_catalog_game), compare_games_ci);
  }
  return canceled ? 0 : 1;
}

int dp_catalog_scan_dirs(
  dp_catalog *cat,
  const char *const *module_dirs,
  int dir_count,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path
) {
  return dp_catalog_scan_dirs_ex(cat, module_dirs, dir_count, entries_dir, profile, copies_store_path, NULL, NULL, NULL);
}

int dp_catalog_scan(
  dp_catalog *cat,
  const char *modules_dir,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path
) {
  const char *dirs[1] = { modules_dir };
  return dp_catalog_scan_dirs(cat, dirs, modules_dir ? 1 : 0, entries_dir, profile, copies_store_path);
}
