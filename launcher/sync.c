/*
 * Player achievement sync, loopback browser sign-in, and device-code sign-in.
 * Pure C11 with zero SDL3 headers; performs zero network calls when sync is off.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "sync.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

#define MAX_JSON_DEPTH 16

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

const char *dp_sync_default_label(void) {
#if defined(__wasm__)
  return "Dreamports in a browser";
#elif defined(_WIN32)
  return "Dreamports on Windows";
#elif defined(__APPLE__)
  return "Dreamports on macOS";
#elif defined(__ANDROID__)
  return "Dreamports on Android";
#else
  return "Dreamports on Linux";
#endif
}

int dp_sync_is_signed_in_for_server(const dp_profile_auth *auth, const char *server_url) {
  if (!auth || !auth->token[0] || !auth->server_url[0]) return 0;
  char norm[256];
  if (!dp_profile_normalize_server_url(server_url && server_url[0] ? server_url : DP_PROFILE_DEFAULT_SERVER,
                                       norm, sizeof norm)) {
    return 0;
  }
  return strcmp(auth->server_url, norm) == 0;
}

/* --- Dynamic String Builder & Bounded JSON Parser ----------------------------------------- */

typedef struct str_buf {
  char *data;
  size_t len;
  size_t cap;
} str_buf;

static int sb_append(str_buf *sb, const char *src, size_t n) {
  if (!sb || n > (8u * 1024u * 1024u) || sb->len > (8u * 1024u * 1024u) - n) return 0;
  size_t need = sb->len + n + 1u;
  if (need > sb->cap) {
    size_t ncap = sb->cap ? sb->cap * 2u : 1024u;
    while (ncap < need) ncap *= 2u;
    char *nb = (char *)realloc(sb->data, ncap);
    if (!nb) return 0;
    sb->data = nb;
    sb->cap = ncap;
  }
  if (n > 0u) memcpy(sb->data + sb->len, src, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
  return 1;
}

static int sb_append_cstr(str_buf *sb, const char *s) {
  return s ? sb_append(sb, s, strlen(s)) : 1;
}

static int sb_append_json_str(str_buf *sb, const char *s) {
  if (!sb_append(sb, "\"", 1u)) return 0;
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
    unsigned char ch = *p;
    if (ch == '"' || ch == '\\') {
      char esc[2] = { '\\', (char)ch };
      if (!sb_append(sb, esc, 2u)) return 0;
    } else if (ch == '\n') {
      if (!sb_append(sb, "\\n", 2u)) return 0;
    } else if (ch == '\r') {
      if (!sb_append(sb, "\\r", 2u)) return 0;
    } else if (ch == '\t') {
      if (!sb_append(sb, "\\t", 2u)) return 0;
    } else if (ch < 0x20u) {
      char esc[7];
      snprintf(esc, sizeof esc, "\\u%04x", (unsigned)ch);
      if (!sb_append(sb, esc, 6u)) return 0;
    } else {
      char c = (char)ch;
      if (!sb_append(sb, &c, 1u)) return 0;
    }
  }
  return sb_append(sb, "\"", 1u);
}

typedef struct json_cursor {
  const char *p;
  const char *end;
} json_cursor;

static void skip_ws(json_cursor *jc) {
  while (jc->p < jc->end) {
    char c = *jc->p;
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') jc->p++;
    else break;
  }
}

static int hex4(const char *s, uint32_t *out) {
  uint32_t v = 0u;
  for (int i = 0; i < 4; i++) {
    char c = s[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (uint32_t)(10 + c - 'a');
    else if (c >= 'A' && c <= 'F') v |= (uint32_t)(10 + c - 'A');
    else return 0;
  }
  *out = v;
  return 1;
}

static int parse_json_string(json_cursor *jc, char *out, size_t out_sz) {
  skip_ws(jc);
  if (jc->p >= jc->end || *jc->p != '"') return 0;
  jc->p++;
  size_t o = 0u;
  int trunc = 0;

  while (jc->p < jc->end) {
    unsigned char c = (unsigned char)*jc->p++;
    if (c == '"') {
      if (out && out_sz) out[o] = '\0';
      return 1;
    }
    if (c < 0x20u) return 0;
    if (c == '\\') {
      if (jc->p >= jc->end) return 0;
      char esc = *jc->p++;
      unsigned char ch = 0;
      if (esc == '"' || esc == '\\' || esc == '/') ch = (unsigned char)esc;
      else if (esc == 'b') ch = '\b';
      else if (esc == 'f') ch = '\f';
      else if (esc == 'n') ch = '\n';
      else if (esc == 'r') ch = '\r';
      else if (esc == 't') ch = '\t';
      else if (esc == 'u') {
        uint32_t cp = 0u;
        if (jc->end - jc->p < 4 || !hex4(jc->p, &cp)) return 0;
        jc->p += 4;
        if (cp == 0u) return 0;
        if (cp < 0x80u) {
          ch = (unsigned char)cp;
        } else if (cp < 0x800u) {
          if (out && o + 2u < out_sz && !trunc) {
            out[o++] = (char)(0xC0u | (cp >> 6));
            out[o++] = (char)(0x80u | (cp & 0x3Fu));
          } else {
            trunc = 1;
          }
          continue;
        } else {
          if (out && o + 3u < out_sz && !trunc) {
            out[o++] = (char)(0xE0u | (cp >> 12));
            out[o++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
            out[o++] = (char)(0x80u | (cp & 0x3Fu));
          } else {
            trunc = 1;
          }
          continue;
        }
      } else {
        return 0;
      }
      if (out && o + 1u < out_sz && !trunc) out[o++] = (char)ch;
      else trunc = 1;
    } else {
      if (out && o + 1u < out_sz && !trunc) out[o++] = (char)c;
      else trunc = 1;
    }
  }
  return 0;
}

static int parse_json_i64(json_cursor *jc, int64_t *out) {
  skip_ws(jc);
  if (jc->p >= jc->end) return 0;
  const char *start = jc->p;
  if (*jc->p == '-') jc->p++;
  if (jc->p >= jc->end || !isdigit((unsigned char)*jc->p)) return 0;
  while (jc->p < jc->end && isdigit((unsigned char)*jc->p)) jc->p++;
  if (jc->p < jc->end && (*jc->p == '.' || *jc->p == 'e' || *jc->p == 'E')) {
    while (jc->p < jc->end && (isdigit((unsigned char)*jc->p) || *jc->p == '.' ||
                               *jc->p == 'e' || *jc->p == 'E' || *jc->p == '+' || *jc->p == '-')) {
      jc->p++;
    }
  }
  size_t len = (size_t)(jc->p - start);
  if (len == 0u || len >= 48u) return 0;
  char num[48];
  memcpy(num, start, len);
  num[len] = '\0';
  char *end = NULL;
  long long v = strtoll(num, &end, 10);
  if (!end || (*end != '\0' && *end != '.')) return 0;
  *out = (int64_t)v;
  return 1;
}

static int skip_json_value(json_cursor *jc, int depth) {
  if (depth > MAX_JSON_DEPTH) return 0;
  skip_ws(jc);
  if (jc->p >= jc->end) return 0;
  char c = *jc->p;
  if (c == '"') return parse_json_string(jc, NULL, 0u);
  if (c == '-' || isdigit((unsigned char)c)) {
    if (*jc->p == '-') jc->p++;
    if (jc->p >= jc->end || !isdigit((unsigned char)*jc->p)) return 0;
    while (jc->p < jc->end && (isdigit((unsigned char)*jc->p) || *jc->p == '.' ||
                               *jc->p == 'e' || *jc->p == 'E' || *jc->p == '+' || *jc->p == '-')) {
      jc->p++;
    }
    return 1;
  }
  if (jc->end - jc->p >= 4 && strncmp(jc->p, "true", 4) == 0) {
    jc->p += 4;
    return 1;
  }
  if (jc->end - jc->p >= 5 && strncmp(jc->p, "false", 5) == 0) {
    jc->p += 5;
    return 1;
  }
  if (jc->end - jc->p >= 4 && strncmp(jc->p, "null", 4) == 0) {
    jc->p += 4;
    return 1;
  }
  if (c == '{') {
    jc->p++;
    skip_ws(jc);
    if (jc->p < jc->end && *jc->p == '}') {
      jc->p++;
      return 1;
    }
    for (;;) {
      if (!parse_json_string(jc, NULL, 0u)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end || *jc->p != ':') return 0;
      jc->p++;
      if (!skip_json_value(jc, depth + 1)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end) return 0;
      if (*jc->p == '}') {
        jc->p++;
        return 1;
      }
      if (*jc->p != ',') return 0;
      jc->p++;
    }
  }
  if (c == '[') {
    jc->p++;
    skip_ws(jc);
    if (jc->p < jc->end && *jc->p == ']') {
      jc->p++;
      return 1;
    }
    for (;;) {
      if (!skip_json_value(jc, depth + 1)) return 0;
      skip_ws(jc);
      if (jc->p >= jc->end) return 0;
      if (*jc->p == ']') {
        jc->p++;
        return 1;
      }
      if (*jc->p != ',') return 0;
      jc->p++;
    }
  }
  return 0;
}

static int find_obj_member(const char *json, size_t len, const char *target_key, json_cursor *out_val) {
  json_cursor jc = { json, json + len };
  skip_ws(&jc);
  if (jc.p >= jc.end || *jc.p != '{') return 0;
  jc.p++;
  skip_ws(&jc);
  if (jc.p < jc.end && *jc.p == '}') return 0;

  char key[128];
  for (;;) {
    if (!parse_json_string(&jc, key, sizeof key)) return 0;
    skip_ws(&jc);
    if (jc.p >= jc.end || *jc.p != ':') return 0;
    jc.p++;
    skip_ws(&jc);
    if (strcmp(key, target_key) == 0) {
      *out_val = jc;
      return 1;
    }
    if (!skip_json_value(&jc, 1)) return 0;
    skip_ws(&jc);
    if (jc.p >= jc.end) return 0;
    if (*jc.p == '}') return 0;
    if (*jc.p != ',') return 0;
    jc.p++;
  }
}

static int json_get_str(const char *json, size_t len, const char *key, char *out, size_t out_sz) {
  if (out && out_sz) out[0] = '\0';
  json_cursor val;
  if (!find_obj_member(json, len, key, &val)) return 0;
  return parse_json_string(&val, out, out_sz);
}

static int json_get_i64(const char *json, size_t len, const char *key, int64_t *out) {
  *out = 0;
  json_cursor val;
  if (!find_obj_member(json, len, key, &val)) return 0;
  return parse_json_i64(&val, out);
}

static int json_get_player_name(const char *json, size_t len, char *out, size_t out_sz) {
  if (out && out_sz) out[0] = '\0';
  json_cursor obj;
  if (!find_obj_member(json, len, "player", &obj)) return 0;
  skip_ws(&obj);
  if (obj.p >= obj.end || *obj.p != '{') return 0;
  return json_get_str(obj.p, (size_t)(obj.end - obj.p), "name", out, out_sz);
}

static void extract_http_error(const dp_http_res *res, char *out, size_t out_sz, const char *fallback) {
  if (res && res->body && res->body_len > 0u) {
    char msg[256];
    if (json_get_str(res->body, res->body_len, "error", msg, sizeof msg) && msg[0]) {
      set_err(out, out_sz, msg);
      return;
    }
  }
  set_err(out, out_sz, fallback);
}

int dp_sync_merge_json_response(
  dp_achievements_store *store,
  const char *json,
  size_t len,
  int *out_pulled,
  char *err,
  size_t err_size
) {
  if (out_pulled) *out_pulled = 0;
  if (!store || !json || len == 0u) {
    set_err(err, err_size, "Empty server response.");
    return 0;
  }

  json_cursor root = { json, json + len };
  if (!skip_json_value(&root, 0)) {
    set_err(err, err_size, "Server returned invalid JSON.");
    return 0;
  }

  json_cursor ach_cur;
  if (!find_obj_member(json, len, "achievements", &ach_cur)) {
    return 1;
  }
  skip_ws(&ach_cur);
  if (ach_cur.p >= ach_cur.end || *ach_cur.p != '{') {
    set_err(err, err_size, "Unexpected achievements format from server.");
    return 0;
  }
  ach_cur.p++;
  skip_ws(&ach_cur);
  if (ach_cur.p < ach_cur.end && *ach_cur.p == '}') return 1;

  int pulled = 0;
  char game[128];
  char ach_id[DP_ACHIEVEMENT_ID_MAX + 1u];

  for (;;) {
    if (!parse_json_string(&ach_cur, game, sizeof game)) {
      set_err(err, err_size, "Malformed game key in server response.");
      return 0;
    }
    skip_ws(&ach_cur);
    if (ach_cur.p >= ach_cur.end || *ach_cur.p != ':') return 0;
    ach_cur.p++;
    skip_ws(&ach_cur);
    if (ach_cur.p >= ach_cur.end || *ach_cur.p != '{') {
      if (!skip_json_value(&ach_cur, 2)) return 0;
    } else {
      ach_cur.p++;
      skip_ws(&ach_cur);
      if (ach_cur.p < ach_cur.end && *ach_cur.p == '}') {
        ach_cur.p++;
      } else {
        for (;;) {
          if (!parse_json_string(&ach_cur, ach_id, sizeof ach_id)) return 0;
          skip_ws(&ach_cur);
          if (ach_cur.p >= ach_cur.end || *ach_cur.p != ':') return 0;
          ach_cur.p++;
          int64_t ts = 0;
          if (!parse_json_i64(&ach_cur, &ts)) return 0;
          if (dp_achievement_id_valid(game) && dp_achievement_id_valid(ach_id) && ts > 0) {
            int merged = dp_achievements_merge_unlock(store, game, ach_id, ts, err, err_size);
            if (merged < 0) return 0;
            if (merged > 0) pulled++;
          }
          skip_ws(&ach_cur);
          if (ach_cur.p >= ach_cur.end) return 0;
          if (*ach_cur.p == '}') {
            ach_cur.p++;
            break;
          }
          if (*ach_cur.p != ',') return 0;
          ach_cur.p++;
        }
      }
    }

    skip_ws(&ach_cur);
    if (ach_cur.p >= ach_cur.end) return 0;
    if (*ach_cur.p == '}') break;
    if (*ach_cur.p != ',') return 0;
    ach_cur.p++;
  }

  if (out_pulled) *out_pulled = pulled;
  return 1;
}

/* --- Auth Activation & Sync Calls --------------------------------------------------------- */

static int finish_sign_in_json(
  const char *norm_server,
  const char *body,
  size_t body_len,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
) {
  dp_profile_auth creds;
  memset(&creds, 0, sizeof creds);
  snprintf(creds.server_url, sizeof creds.server_url, "%s", norm_server);
  if (!json_get_str(body, body_len, "token", creds.token, sizeof creds.token) ||
      strncmp(creds.token, "dpa_", 4) != 0) {
    memset(&creds, 0, sizeof creds);
    set_err(err, err_size, "Server did not return a valid app token.");
    return 0;
  }
  if (!json_get_player_name(body, body_len, creds.player_name, sizeof creds.player_name) ||
      !creds.player_name[0]) {
    snprintf(creds.player_name, sizeof creds.player_name, "Player");
  }
  (void)json_get_i64(body, body_len, "expires", &creds.expires_ms);

  int in_memory = (store && store->path[0] == '\0') ? 1 : 0;
  if (!in_memory && !dp_profile_save_auth(profile, &creds, err, err_size)) {
    memset(&creds, 0, sizeof creds);
    return 0;
  }
  *auth = creds;
  memset(&creds, 0, sizeof creds);

  snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s", norm_server);
  profile->settings.sync_enabled = 1;
  if (!in_memory && !dp_profile_save_settings(profile, err, err_size)) return 0;

  dp_sync_result sync_r;
  memset(&sync_r, 0, sizeof sync_r);
  if (!dp_sync_achievements(profile, auth, store, &sync_r, err, err_size)) return 0;

  if (out_res) {
    *out_res = sync_r;
    snprintf(out_res->player_name, sizeof out_res->player_name, "%s", auth->player_name);
    snprintf(out_res->message, sizeof out_res->message, "Signed in as %s.", auth->player_name);
  }
  return 1;
}

int dp_sync_begin_loopback(dp_sync_flow *flow, const char *server_url, char *err, size_t err_size) {
  if (!flow) return 0;
  dp_sync_flow_cancel(flow);

  char norm[256];
  if (!dp_profile_normalize_server_url(server_url && server_url[0] ? server_url : DP_PROFILE_DEFAULT_SERVER,
                                       norm, sizeof norm)) {
    set_err(err, err_size, "Server address must use https:// (or http://127.0.0.1 / localhost).");
    return 0;
  }

  uint8_t ver_raw[32];
  uint8_t state_raw[18];
  if (!dp_net_random_bytes(ver_raw, sizeof ver_raw) || !dp_net_random_bytes(state_raw, sizeof state_raw)) {
    set_err(err, err_size, "Could not generate random PKCE verifier.");
    return 0;
  }

  char verifier[64];
  char state[48];
  char challenge[64];
  uint8_t digest[32];
  if (!dp_net_base64url_encode(ver_raw, sizeof ver_raw, verifier, sizeof verifier) ||
      !dp_net_base64url_encode(state_raw, sizeof state_raw, state, sizeof state)) {
    memset(ver_raw, 0, sizeof ver_raw);
    memset(verifier, 0, sizeof verifier);
    set_err(err, err_size, "Failed encoding PKCE verifier.");
    return 0;
  }
  dp_net_sha256(verifier, strlen(verifier), digest);
  if (!dp_net_base64url_encode(digest, sizeof digest, challenge, sizeof challenge)) {
    memset(ver_raw, 0, sizeof ver_raw);
    memset(verifier, 0, sizeof verifier);
    set_err(err, err_size, "Failed encoding PKCE challenge.");
    return 0;
  }
  memset(ver_raw, 0, sizeof ver_raw);

  uint16_t port = 0;
  dp_loopback_server *srv = dp_loopback_start(&port, err, err_size);
  if (!srv) {
    memset(verifier, 0, sizeof verifier);
    return 0;
  }

  char enc_label[160];
  if (!dp_net_url_encode(dp_sync_default_label(), enc_label, sizeof enc_label)) {
    dp_loopback_close(srv);
    memset(verifier, 0, sizeof verifier);
    set_err(err, err_size, "Failed encoding app label.");
    return 0;
  }

  int n = snprintf(
    flow->open_url, sizeof flow->open_url,
    "%s/profile/?app=loopback&port=%u&state=%s&challenge=%s&label=%s",
    norm, (unsigned)port, state, challenge, enc_label
  );
  if (n <= 0 || (size_t)n >= sizeof flow->open_url) {
    dp_loopback_close(srv);
    memset(verifier, 0, sizeof verifier);
    set_err(err, err_size, "Sign-in URL too long.");
    return 0;
  }

  flow->kind = DP_SYNC_FLOW_LOOPBACK;
  snprintf(flow->server_url, sizeof flow->server_url, "%s", norm);
  snprintf(flow->pkce_verifier, sizeof flow->pkce_verifier, "%s", verifier);
  snprintf(flow->pkce_state, sizeof flow->pkce_state, "%s", state);
  flow->expires_ms = (int64_t)dp_net_clock_ms() + (10LL * 60LL * 1000LL);
  flow->loopback = srv;
  memset(verifier, 0, sizeof verifier);
  return 1;
}

int dp_sync_poll_loopback_code(
  dp_sync_flow *flow,
  char *out_code,
  size_t code_sz,
  char *err,
  size_t err_size
) {
  if (out_code && code_sz > 0u) out_code[0] = '\0';
  if (!flow || flow->kind != DP_SYNC_FLOW_LOOPBACK || !flow->loopback) {
    set_err(err, err_size, "No active browser sign-in.");
    return -1;
  }
  if (flow->expires_ms > 0 && (int64_t)dp_net_clock_ms() >= flow->expires_ms) {
    set_err(err, err_size, "Browser sign-in timed out. Try again from the app.");
    dp_sync_flow_cancel(flow);
    return -1;
  }

  char code[128];
  char state[128];
  char cb_err[256];
  int pr = dp_loopback_poll(flow->loopback, code, sizeof code, state, sizeof state, cb_err, sizeof cb_err);
  if (pr == 0) return 0;
  if (pr < 0) {
    set_err(err, err_size, cb_err[0] ? cb_err : "Browser sign-in failed.");
    dp_sync_flow_cancel(flow);
    return -1;
  }

  if (!dp_net_consttime_eq(state, flow->pkce_state)) {
    memset(code, 0, sizeof code);
    set_err(err, err_size, "Sign-in state mismatch. Try again from the app.");
    dp_sync_flow_cancel(flow);
    return -1;
  }

  dp_loopback_close(flow->loopback);
  flow->loopback = NULL;
  if (out_code && code_sz > 0u) {
    int w = snprintf(out_code, code_sz, "%s", code);
    memset(code, 0, sizeof code);
    if (w <= 0 || (size_t)w >= code_sz) {
      set_err(err, err_size, "Sign-in code buffer too small.");
      dp_sync_flow_cancel(flow);
      return -1;
    }
  } else {
    memset(code, 0, sizeof code);
  }
  return 1;
}

int dp_sync_finish_loopback_code(
  dp_sync_flow *flow,
  const char *code,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
) {
  if (out_res) memset(out_res, 0, sizeof *out_res);
  if (!flow || flow->kind != DP_SYNC_FLOW_LOOPBACK || !code || !code[0]) {
    set_err(err, err_size, "No active browser sign-in.");
    dp_sync_flow_cancel(flow);
    return -1;
  }

  str_buf req_json = { NULL, 0u, 0u };
  if (!sb_append_cstr(&req_json, "{\"code\":") ||
      !sb_append_json_str(&req_json, code) ||
      !sb_append_cstr(&req_json, ",\"verifier\":") ||
      !sb_append_json_str(&req_json, flow->pkce_verifier) ||
      !sb_append_cstr(&req_json, "}")) {
    free(req_json.data);
    dp_sync_flow_cancel(flow);
    set_err(err, err_size, "Out of memory.");
    return -1;
  }

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "POST";
  req.server_url = flow->server_url;
  req.path_query = "/api/app/token";
  req.json_body = req_json.data;
  req.body_len = req_json.len;

  dp_http_res res;
  int net_ok = dp_http_request(&req, &res, err, err_size);
  if (req_json.data) memset(req_json.data, 0, req_json.len);
  free(req_json.data);

  if (!net_ok) {
    dp_sync_flow_cancel(flow);
    return -1;
  }

  int done_ok = 0;
  if (res.status_code >= 200 && res.status_code < 300) {
    done_ok = finish_sign_in_json(flow->server_url, res.body, res.body_len, profile, auth, store, out_res, err, err_size);
  } else {
    extract_http_error(&res, err, err_size, "Sign-in code exchange failed.");
  }
  if (res.body) memset(res.body, 0, res.body_len);
  dp_http_res_free(&res);
  dp_sync_flow_cancel(flow);
  return done_ok ? 1 : -1;
}

int dp_sync_poll_loopback(
  dp_sync_flow *flow,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
) {
  if (out_res) memset(out_res, 0, sizeof *out_res);
  char code[128];
  int cr = dp_sync_poll_loopback_code(flow, code, sizeof code, err, err_size);
  if (cr <= 0) return cr;
  int fr = dp_sync_finish_loopback_code(flow, code, profile, auth, store, out_res, err, err_size);
  memset(code, 0, sizeof code);
  return fr;
}

int dp_sync_begin_device(dp_sync_flow *flow, const char *server_url, int64_t now_ms, char *err, size_t err_size) {
  if (!flow) return 0;
  dp_sync_flow_cancel(flow);

  char norm[256];
  if (!dp_profile_normalize_server_url(server_url && server_url[0] ? server_url : DP_PROFILE_DEFAULT_SERVER,
                                       norm, sizeof norm)) {
    set_err(err, err_size, "Server address must use https:// (or http://127.0.0.1 / localhost).");
    return 0;
  }

  str_buf body = { NULL, 0u, 0u };
  if (!sb_append_cstr(&body, "{\"label\":") ||
      !sb_append_json_str(&body, dp_sync_default_label()) ||
      !sb_append_cstr(&body, "}")) {
    free(body.data);
    set_err(err, err_size, "Out of memory.");
    return 0;
  }

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "POST";
  req.server_url = norm;
  req.path_query = "/api/app/device/start";
  req.json_body = body.data;
  req.body_len = body.len;

  dp_http_res res;
  int net_ok = dp_http_request(&req, &res, err, err_size);
  free(body.data);
  if (!net_ok) return 0;

  if (res.status_code < 200 || res.status_code >= 300) {
    extract_http_error(&res, err, err_size, "Could not start device sign-in.");
    dp_http_res_free(&res);
    return 0;
  }

  char dev_code[96];
  char u_code[32];
  char verify_url[768];
  int64_t interval_s = 5;
  int64_t expires_in = 600;
  if (!json_get_str(res.body, res.body_len, "device_code", dev_code, sizeof dev_code) || !dev_code[0] ||
      !json_get_str(res.body, res.body_len, "user_code", u_code, sizeof u_code) || !u_code[0]) {
    dp_http_res_free(&res);
    set_err(err, err_size, "Server returned invalid device code data.");
    return 0;
  }
  if (!json_get_str(res.body, res.body_len, "url", verify_url, sizeof verify_url) || !verify_url[0]) {
    snprintf(verify_url, sizeof verify_url, "%s/profile/?app=code", norm);
  }
  (void)json_get_i64(res.body, res.body_len, "interval", &interval_s);
  (void)json_get_i64(res.body, res.body_len, "expires_in", &expires_in);
  dp_http_res_free(&res);

  if (interval_s < 1 || interval_s > 60) interval_s = 5;
  if (expires_in < 30 || expires_in > 3600) expires_in = 600;

  flow->kind = DP_SYNC_FLOW_DEVICE;
  snprintf(flow->server_url, sizeof flow->server_url, "%s", norm);
  snprintf(flow->device_code, sizeof flow->device_code, "%s", dev_code);
  snprintf(flow->user_code, sizeof flow->user_code, "%s", u_code);
  snprintf(flow->open_url, sizeof flow->open_url, "%s", verify_url);
  flow->poll_interval_s = (int)interval_s;
  flow->next_poll_ms = now_ms + interval_s * 1000;
  flow->expires_ms = now_ms + expires_in * 1000;
  memset(dev_code, 0, sizeof dev_code);
  return 1;
}

int dp_sync_poll_device(
  dp_sync_flow *flow,
  int64_t now_ms,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
) {
  if (out_res) memset(out_res, 0, sizeof *out_res);
  if (!flow || flow->kind != DP_SYNC_FLOW_DEVICE || !flow->device_code[0]) {
    set_err(err, err_size, "No active device sign-in.");
    return -1;
  }
  if (flow->expires_ms > 0 && now_ms >= flow->expires_ms) {
    dp_sync_flow_cancel(flow);
    set_err(err, err_size, "That device code expired. Start again.");
    return -1;
  }
  if (now_ms < flow->next_poll_ms) return 0;

  str_buf body = { NULL, 0u, 0u };
  if (!sb_append_cstr(&body, "{\"device_code\":") ||
      !sb_append_json_str(&body, flow->device_code) ||
      !sb_append_cstr(&body, "}")) {
    free(body.data);
    set_err(err, err_size, "Out of memory.");
    return -1;
  }

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "POST";
  req.server_url = flow->server_url;
  req.path_query = "/api/app/device/poll";
  req.json_body = body.data;
  req.body_len = body.len;

  dp_http_res res;
  int net_ok = dp_http_request(&req, &res, err, err_size);
  if (body.data) memset(body.data, 0, body.len);
  free(body.data);

  if (!net_ok) {
    flow->next_poll_ms = now_ms + (int64_t)flow->poll_interval_s * 1000;
    return 0;
  }

  if (res.status_code == 410) {
    extract_http_error(&res, err, err_size, "That device code has expired.");
    dp_http_res_free(&res);
    dp_sync_flow_cancel(flow);
    return -1;
  }

  char status[32];
  if (!json_get_str(res.body, res.body_len, "status", status, sizeof status)) status[0] = '\0';

  if (strcmp(status, "pending") == 0) {
    dp_http_res_free(&res);
    flow->next_poll_ms = now_ms + (int64_t)flow->poll_interval_s * 1000;
    return 0;
  }
  if (strcmp(status, "cancelled") == 0) {
    dp_http_res_free(&res);
    dp_sync_flow_cancel(flow);
    set_err(err, err_size, "Device sign-in was cancelled.");
    return -1;
  }
  if (strcmp(status, "approved") == 0 && res.status_code >= 200 && res.status_code < 300) {
    int ok = finish_sign_in_json(flow->server_url, res.body, res.body_len, profile, auth, store, out_res, err, err_size);
    if (res.body) memset(res.body, 0, res.body_len);
    dp_http_res_free(&res);
    dp_sync_flow_cancel(flow);
    return ok ? 1 : -1;
  }

  extract_http_error(&res, err, err_size, "Device sign-in failed.");
  dp_http_res_free(&res);
  dp_sync_flow_cancel(flow);
  return -1;
}

void dp_sync_flow_cancel(dp_sync_flow *flow) {
  if (!flow) return;
  if (flow->loopback) {
    dp_loopback_close(flow->loopback);
    flow->loopback = NULL;
  }
  memset(flow, 0, sizeof *flow);
}

/** The server these syncs go to, in its one spelling; 0 when it isn't an address the launcher takes. */
static int sync_server(const dp_profile *profile, char *out, size_t out_size) {
  const char *srv = profile->settings.server_url[0] ? profile->settings.server_url : DP_PROFILE_DEFAULT_SERVER;
  return dp_profile_normalize_server_url(srv, out, out_size);
}

/** Every unlock in `store`, as the server takes them; `out` stays empty when there are none. 0 when memory ran out. */
static int whole_list_body(const dp_achievements_store *store, str_buf *out) {
  if (!store || store->count == 0u) return 1;
  if (!sb_append_cstr(out, "{\"games\":{")) return 0;
  uint32_t games_written = 0u;
  for (uint32_t i = 0u; i < store->count; i++) {
    const char *gid = store->items[i].game_id;
    int seen = 0;
    for (uint32_t j = 0u; j < i; j++) {
      if (strcmp(store->items[j].game_id, gid) == 0) {
        seen = 1;
        break;
      }
    }
    if (seen) continue;
    if (games_written > 0u && !sb_append_cstr(out, ",")) return 0;
    if (!sb_append_json_str(out, gid) || !sb_append_cstr(out, ":{")) return 0;
    uint32_t items_written = 0u;
    for (uint32_t k = i; k < store->count; k++) {
      if (strcmp(store->items[k].game_id, gid) != 0) continue;
      char num[32];
      snprintf(num, sizeof num, "%lld", (long long)store->items[k].timestamp_ms);
      if (items_written > 0u && !sb_append_cstr(out, ",")) return 0;
      if (!sb_append_json_str(out, store->items[k].id) || !sb_append_cstr(out, ":") || !sb_append_cstr(out, num)) return 0;
      items_written++;
    }
    if (!sb_append_cstr(out, "}")) return 0;
    games_written++;
  }
  return sb_append_cstr(out, "}}");
}

/** The site no longer takes this sign-in: it is forgotten here too. */
static void sign_in_revoked(const dp_profile *profile, dp_profile_auth *auth, int in_memory) {
  if (!in_memory && profile && profile->auth_path[0]) {
    (void)dp_profile_clear_auth(profile, NULL, 0u);
  }
  if (auth) memset(auth, 0, sizeof *auth);
}

int dp_sync_achievements(
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
) {
  if (out_res) memset(out_res, 0, sizeof *out_res);
  if (!profile || !profile->settings.sync_enabled) {
    return 1;
  }

  char norm[256];
  if (!sync_server(profile, norm, sizeof norm)) {
    set_err(err, err_size, "Server address is invalid.");
    return 0;
  }
  if (!dp_sync_is_signed_in_for_server(auth, norm)) {
    set_err(err, err_size, "Sign in to sync achievements with this server.");
    return 0;
  }

  str_buf body = { NULL, 0u, 0u };
  if (!whole_list_body(store, &body)) {
    free(body.data);
    set_err(err, err_size, "Out of memory.");
    return 0;
  }

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = body.data ? "POST" : "GET";
  req.server_url = norm;
  req.path_query = "/api/app/achievements";
  req.bearer_token = auth->token;
  req.json_body = body.data;
  req.body_len = body.len;

  dp_http_res res;
  int net_ok = dp_http_request(&req, &res, err, err_size);
  free(body.data);
  if (!net_ok) return 0;

  int in_memory = (store && store->path[0] == '\0') ? 1 : 0;
  if (res.status_code == 401) {
    dp_http_res_free(&res);
    sign_in_revoked(profile, auth, in_memory);
    if (out_res) out_res->signed_out_401 = 1;
    set_err(err, err_size, "App sign-in was revoked. Sign in again.");
    return 0;
  }
  if (res.status_code < 200 || res.status_code >= 300) {
    extract_http_error(&res, err, err_size, "Achievement sync failed.");
    dp_http_res_free(&res);
    return 0;
  }

  int pulled = 0;
  int merge_ok = dp_sync_merge_json_response(store, res.body, res.body_len, &pulled, err, err_size);
  dp_http_res_free(&res);
  if (!merge_ok) return 0;

  if (out_res) {
    out_res->synced = 1;
    out_res->pulled_count = pulled;
    snprintf(out_res->player_name, sizeof out_res->player_name, "%s", auth->player_name);
    snprintf(out_res->message, sizeof out_res->message, "Synced achievements (%d new from profile).", pulled);
  }
  return 1;
}

/* --- Sending behind the game and the menu ------------------------------------------------- */

/*
 * One thread sends, and it only ever sees a request's own copies: the address, the sign-in and the words. The
 * profile, the sign-in and the list of unlocks are read and changed by the launcher's thread alone.
 *
 * At most one request waits behind the one on its way. An unlock that finds one waiting takes its place with the
 * whole list, which holds them both, so a server that never answers leaves no queue behind it.
 */
typedef struct sync_request {
  int whole; /* the whole list, whose answer is joined to the list here; otherwise one unlock */
  char server_url[256];
  char token[128];
  char *body; /* NULL asks for the player's list and has nothing to add to it */
  size_t body_len;
  dp_http_res res;
} sync_request;

static struct {
#ifdef _WIN32
  SRWLOCK lock;
  HANDLE thread;
#else
  pthread_mutex_t lock;
  pthread_t thread;
#endif
  int has_thread; /* `thread` was started and not yet joined; only the launcher's thread reads or writes it */
  int sending;    /* the thread has something to send still */
  sync_request *waiting;
  sync_request *answer; /* the last answer that matters, until it's taken in */
} s_behind = {
#ifdef _WIN32
  .lock = SRWLOCK_INIT,
#else
  .lock = PTHREAD_MUTEX_INITIALIZER,
#endif
};

static void behind_lock(void) {
#ifdef _WIN32
  AcquireSRWLockExclusive(&s_behind.lock);
#else
  pthread_mutex_lock(&s_behind.lock);
#endif
}

static void behind_unlock(void) {
#ifdef _WIN32
  ReleaseSRWLockExclusive(&s_behind.lock);
#else
  pthread_mutex_unlock(&s_behind.lock);
#endif
}

static void request_free(sync_request *one) {
  if (!one) return;
  dp_http_res_free(&one->res);
  free(one->body);
  memset(one, 0, sizeof *one); /* the sign-in goes too */
  free(one);
}

static void send_waiting(void) {
  for (;;) {
    behind_lock();
    sync_request *one = s_behind.waiting;
    s_behind.waiting = NULL;
    if (!one) s_behind.sending = 0;
    behind_unlock();
    if (!one) return;

    dp_http_req req;
    memset(&req, 0, sizeof req);
    req.method = one->body ? "POST" : "GET";
    req.server_url = one->server_url;
    req.path_query = "/api/app/achievements";
    req.bearer_token = one->token;
    req.json_body = one->body;
    req.body_len = one->body_len;
    char err[256];
    int answered = dp_http_request(&req, &one->res, err, sizeof err);

    /* What didn't arrive is still in the list on this device and goes with the next whole one. */
    int matters = answered &&
                  (one->res.status_code == 401 || (one->whole && one->res.status_code >= 200 && one->res.status_code < 300));
    if (matters) {
      behind_lock();
      sync_request *older = s_behind.answer;
      s_behind.answer = one;
      behind_unlock();
      one = older;
    }
    request_free(one);
  }
}

#ifdef _WIN32
static unsigned __stdcall behind_thread(void *arg) {
  (void)arg;
  send_waiting();
  return 0u;
}
#else
static void *behind_thread(void *arg) {
  (void)arg;
  send_waiting();
  return NULL;
}
#endif

/** Waits for a thread that has nothing left to send to be gone. */
static void behind_join(void) {
  if (!s_behind.has_thread) return;
#ifdef _WIN32
  (void)WaitForSingleObject(s_behind.thread, INFINITE);
  CloseHandle(s_behind.thread);
#else
  (void)pthread_join(s_behind.thread, NULL);
#endif
  s_behind.has_thread = 0;
}

static int behind_start(void) {
  behind_join();
#ifdef _WIN32
  uintptr_t h = _beginthreadex(NULL, 0u, behind_thread, NULL, 0u, NULL);
  if (h == 0u) return 0;
  s_behind.thread = (HANDLE)h;
#else
  if (pthread_create(&s_behind.thread, NULL, behind_thread, NULL) != 0) return 0;
#endif
  s_behind.has_thread = 1;
  return 1;
}

/** Puts `one` in line, in the place of the one that waited there, and has a thread send it. */
static int send_behind(sync_request *one) {
  behind_lock();
  sync_request *older = s_behind.waiting;
  int already = s_behind.sending;
  s_behind.waiting = one;
  s_behind.sending = 1;
  behind_unlock();
  request_free(older);
  if (already || behind_start()) return 1;

  behind_lock();
  s_behind.waiting = NULL;
  s_behind.sending = 0;
  behind_unlock();
  request_free(one);
  return 0;
}

/** A request with the player's sign-in and no words yet; NULL when syncing is off or nobody is signed in. */
static sync_request *request_new(const dp_profile *profile, const dp_profile_auth *auth) {
  char norm[256];
  if (!profile || !profile->settings.sync_enabled || !sync_server(profile, norm, sizeof norm) ||
      !dp_sync_is_signed_in_for_server(auth, norm)) {
    return NULL;
  }
  sync_request *one = (sync_request *)calloc(1u, sizeof *one);
  if (!one) return NULL;
  snprintf(one->server_url, sizeof one->server_url, "%s", norm);
  snprintf(one->token, sizeof one->token, "%s", auth->token);
  return one;
}

int dp_sync_send_achievements(const dp_profile *profile, const dp_profile_auth *auth, const dp_achievements_store *store) {
  sync_request *one = request_new(profile, auth);
  if (!one) return 0;
  str_buf body = { NULL, 0u, 0u };
  if (!whole_list_body(store, &body)) {
    free(body.data);
    request_free(one);
    return 0;
  }
  one->whole = 1;
  one->body = body.data;
  one->body_len = body.len;
  return send_behind(one);
}

int dp_sync_send_unlock(
  const dp_profile *profile,
  const dp_profile_auth *auth,
  const dp_achievements_store *store,
  const char *game_id,
  const char *ach_id,
  int64_t timestamp_ms
) {
  if (!dp_achievement_id_valid(game_id) || !dp_achievement_id_valid(ach_id) || timestamp_ms <= 0) return 0;
  behind_lock();
  int one_waits = s_behind.waiting != NULL;
  behind_unlock();
  if (one_waits) return dp_sync_send_achievements(profile, auth, store);

  sync_request *one = request_new(profile, auth);
  if (!one) return 0;
  char num[32];
  snprintf(num, sizeof num, "%lld", (long long)timestamp_ms);
  str_buf body = { NULL, 0u, 0u };
  if (!sb_append_cstr(&body, "{\"game\":") || !sb_append_json_str(&body, game_id) ||
      !sb_append_cstr(&body, ",\"earned\":{") || !sb_append_json_str(&body, ach_id) ||
      !sb_append_cstr(&body, ":") || !sb_append_cstr(&body, num) || !sb_append_cstr(&body, "}}")) {
    free(body.data);
    request_free(one);
    return 0;
  }
  one->body = body.data;
  one->body_len = body.len;
  return send_behind(one);
}

int dp_sync_take_answer_ex(
  const dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  int *out_revoked
) {
  if (out_revoked) *out_revoked = 0;
  char norm[256];
  int syncing = profile && profile->settings.sync_enabled && sync_server(profile, norm, sizeof norm) &&
                dp_sync_is_signed_in_for_server(auth, norm);
  behind_lock();
  sync_request *answer = s_behind.answer;
  sync_request *unsent = syncing ? NULL : s_behind.waiting;
  s_behind.answer = NULL;
  if (unsent) s_behind.waiting = NULL;
  behind_unlock();
  request_free(unsent);

  int gained = 0;
  int in_memory = (store && store->path[0] == '\0') ? 1 : 0;
  /* an answer to a sign-in that isn't the one in use any more says nothing about this one */
  if (answer && syncing && strcmp(answer->token, auth->token) == 0 && strcmp(answer->server_url, norm) == 0) {
    if (answer->res.status_code == 401) {
      sign_in_revoked(profile, auth, in_memory);
      if (out_revoked) *out_revoked = 1;
    } else {
      char err[256];
      (void)dp_sync_merge_json_response(store, answer->res.body, answer->res.body_len, &gained, err, sizeof err);
    }
  }
  request_free(answer);
  return gained > 0;
}

int dp_sync_take_answer(const dp_profile *profile, dp_profile_auth *auth, dp_achievements_store *store) {
  return dp_sync_take_answer_ex(profile, auth, store, NULL);
}

int dp_sync_wait_sent(int wait_ms) {
  const uint64_t until = dp_net_clock_ms() + (uint64_t)(wait_ms > 0 ? wait_ms : 0);
  for (;;) {
    behind_lock();
    int sending = s_behind.sending;
    behind_unlock();
    if (!sending) {
      behind_join();
      return 1;
    }
    if (dp_net_clock_ms() >= until) return 0;
    dp_net_rest_ms(10);
  }
}

int dp_sync_sign_out(const dp_profile *profile, dp_profile_auth *auth, char *err, size_t err_size) {
  if (!profile) return 0;
  const char *srv = profile->settings.server_url[0] ? profile->settings.server_url : DP_PROFILE_DEFAULT_SERVER;
  if (dp_sync_is_signed_in_for_server(auth, srv)) {
    dp_http_req req;
    memset(&req, 0, sizeof req);
    req.method = "POST";
    req.server_url = srv;
    req.path_query = "/api/app/sign-out";
    req.bearer_token = auth->token;
    req.json_body = "{}";
    req.body_len = 2u;
    req.timeout_ms = 3000;

    dp_http_res res;
    char net_err[128];
    if (dp_http_request(&req, &res, net_err, sizeof net_err)) {
      dp_http_res_free(&res);
    }
  }
  if (auth) memset(auth, 0, sizeof *auth);
  if (!profile->auth_path[0]) return 1;
  return dp_profile_clear_auth(profile, err, err_size);
}
