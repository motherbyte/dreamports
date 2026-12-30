/*
 * Pure C11 unit tests, fuzz safety checks, and Worker e2e test helpers for
 * profile sync, HTTPS/HTTP loopback transport, PKCE, and auth.tsv isolation.
 * Zero SDL3 headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "achievements.h"
#include "net.h"
#include "profile.h"
#include "profile_archive.h"
#include "sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET test_sock_t;
#define TEST_INVALID_SOCK INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
typedef int test_sock_t;
#define TEST_INVALID_SOCK (-1)
#endif
#ifdef __linux__
#include <sys/prctl.h>
#endif

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "FAIL (%s:%d): %s\n", __FILE__, __LINE__, (msg));       \
      return 1;                                                                \
    }                                                                          \
  } while (0)

static void sleep_ms(int ms) {
#ifdef _WIN32
  Sleep((DWORD)ms);
#else
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  (void)nanosleep(&ts, NULL);
#endif
}

static void t_sock_close(test_sock_t s) {
  if (s == TEST_INVALID_SOCK) return;
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
}

static test_sock_t listen_loopback_nonblock(uint16_t *out_port) {
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  test_sock_t s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == TEST_INVALID_SOCK) return TEST_INVALID_SOCK;
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(s, 4) != 0) {
    t_sock_close(s);
    return TEST_INVALID_SOCK;
  }
  socklen_t alen = (socklen_t)sizeof addr;
  if (getsockname(s, (struct sockaddr *)&addr, &alen) != 0) {
    t_sock_close(s);
    return TEST_INVALID_SOCK;
  }
  *out_port = ntohs(addr.sin_port);
#ifdef _WIN32
  u_long nb = 1UL;
  ioctlsocket(s, FIONBIO, &nb);
#else
  int fl = fcntl(s, F_GETFL, 0);
  if (fl >= 0) fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
  return s;
}

static test_sock_t connect_loopback(uint16_t port) {
  test_sock_t s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == TEST_INVALID_SOCK) return TEST_INVALID_SOCK;
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(port);
  if (connect(s, (struct sockaddr *)&addr, sizeof addr) != 0) {
    t_sock_close(s);
    return TEST_INVALID_SOCK;
  }
  return s;
}

static int test_url_normalization_and_pkce(void) {
  char out[256];
  CHECK(dp_profile_normalize_server_url("  https://DreamPorts.NET/  ", out, sizeof out), "https normalize");
  CHECK(strcmp(out, "https://dreamports.net") == 0, "lowercase + strip slash");

  CHECK(dp_profile_normalize_server_url("https://dreamports.net:443", out, sizeof out), "strip 443");
  CHECK(strcmp(out, "https://dreamports.net") == 0, "default 443 removed");

  CHECK(dp_profile_normalize_server_url("http://127.0.0.1:8787/", out, sizeof out), "loopback http ok");
  CHECK(strcmp(out, "http://127.0.0.1:8787") == 0, "loopback normalized");

  CHECK(dp_profile_normalize_server_url("http://LOCALHOST:8080", out, sizeof out), "localhost http ok");
  CHECK(strcmp(out, "http://localhost:8080") == 0, "localhost normalized");

  CHECK(!dp_profile_normalize_server_url("http://dreamports.net", out, sizeof out), "reject remote http");
  CHECK(!dp_profile_normalize_server_url("http://example.com:8787", out, sizeof out), "reject other http");
  CHECK(!dp_profile_normalize_server_url("https://user@dreamports.net", out, sizeof out), "reject userinfo");
  CHECK(!dp_profile_normalize_server_url("https://dreamports.net/api", out, sizeof out), "reject path");

  /* a source of releases: a release address as before, or a folder's full path */
  char src[DP_PROFILE_SOURCE_MAX];
  CHECK(dp_profile_normalize_source(" https://Example.ORG/releases/ ", src, sizeof src), "source: https");
  CHECK(strcmp(src, "https://example.org/releases") == 0, "source: https normalized");
  CHECK(dp_profile_source_is_web(src), "source: https is the web");
  CHECK(!dp_profile_normalize_source("http://example.org/releases", src, sizeof src), "source: reject remote http");
  CHECK(dp_profile_normalize_source("/media/usb/dreamports/", src, sizeof src), "source: a folder");
  CHECK(strcmp(src, "/media/usb/dreamports") == 0, "source: a folder loses its last slash");
  CHECK(!dp_profile_source_is_web(src), "source: a folder is not the web");
  CHECK(dp_profile_normalize_source("file:///media/usb/My Games", src, sizeof src), "source: file address");
  CHECK(strcmp(src, "/media/usb/My Games") == 0, "source: file address is its path");
  CHECK(dp_profile_normalize_source("file:///C:/Games/Dreamports/", src, sizeof src), "source: file address of a drive");
  CHECK(strcmp(src, "C:/Games/Dreamports") == 0, "source: a drive's path");
  CHECK(dp_profile_normalize_source("D:\\Releases\\", src, sizeof src), "source: a drive with backslashes");
  CHECK(strcmp(src, "D:\\Releases") == 0, "source: a drive's folder loses its last backslash");
  CHECK(dp_profile_normalize_source("/", src, sizeof src) && strcmp(src, "/") == 0, "source: the root stays");
  CHECK(!dp_profile_normalize_source("releases", src, sizeof src), "source: reject a path that is not full");
  CHECK(!dp_profile_normalize_source("../releases", src, sizeof src), "source: reject a path from here");
  CHECK(!dp_profile_normalize_source("ftp://example.org/releases", src, sizeof src), "source: reject other schemes");
  CHECK(!dp_profile_normalize_source("/media/usb\n/etc", src, sizeof src), "source: reject a line break");
  CHECK(!dp_profile_normalize_source("", src, sizeof src), "source: reject nothing");

  /* Radicle release sources: rad:<rid> and rad://<seed>/<rid> with optional subpath and ref */
  char rseed[256], rrid[80], rref[80], rsub[256];
  CHECK(dp_profile_normalize_source(" rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/ ", src, sizeof src), "source: bare rad");
  CHECK(strcmp(src, "rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P") == 0, "source: bare rad normalized");
  CHECK(dp_profile_source_is_radicle(src) && !dp_profile_source_is_web(src), "source: radicle is not web");
  CHECK(dp_profile_normalize_source("RAD://Iris.Radicle.XYZ/z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/dist#v1-releases", src, sizeof src),
        "source: rad:// host with subpath and ref");
  CHECK(strcmp(src, "rad://iris.radicle.xyz/rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/dist#v1-releases") == 0,
        "source: rad:// normalized");
  CHECK(dp_profile_parse_radicle_source(src, rseed, sizeof rseed, rrid, sizeof rrid, rref, sizeof rref, rsub, sizeof rsub),
        "parse normalized rad:// source");
  CHECK(strcmp(rseed, "https://iris.radicle.xyz") == 0, "parsed remote radicle seed defaults to https");
  CHECK(strcmp(rrid, "rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P") == 0, "parsed normalized rid");
  CHECK(strcmp(rsub, "dist") == 0 && strcmp(rref, "v1-releases") == 0, "parsed subpath and ref");
  CHECK(dp_profile_normalize_source("rad://127.0.0.1:8780/rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P#head", src, sizeof src),
        "source: rad:// loopback with port and ref");
  CHECK(dp_profile_parse_radicle_source(src, rseed, sizeof rseed, rrid, sizeof rrid, rref, sizeof rref, rsub, sizeof rsub),
        "parse loopback rad:// source");
  CHECK(strcmp(rseed, "http://127.0.0.1:8780") == 0 && strcmp(rref, "head") == 0 && rsub[0] == '\0',
        "loopback radicle seed uses http");
  CHECK(dp_profile_normalize_source("https://iris.radicle.xyz/raw/rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/head", src, sizeof src),
        "source: https raw rad: URL with colon allowed in path");
  CHECK(!dp_profile_normalize_source("rad:bad", src, sizeof src), "source: reject short rid");
  CHECK(!dp_profile_normalize_source("rad:x4RM3Dzp3YbfKwRXg2Y98cVrXn13P", src, sizeof src), "source: reject non-z rid");
  CHECK(!dp_profile_normalize_source("rad:z0RM3Dzp3YbfKwRXg2Y98cVrXn13P", src, sizeof src), "source: reject non-base58 rid");
  CHECK(!dp_profile_normalize_source("rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P/../etc", src, sizeof src), "source: reject .. subpath");
  CHECK(!dp_profile_normalize_source("rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P#", src, sizeof src), "source: reject empty ref");
  CHECK(!dp_profile_normalize_source("rad://iris.radicle.xyz", src, sizeof src), "source: reject rad:// without rid");
  CHECK(!dp_profile_normalize_server_url("https://dreamports.net?x=1", out, sizeof out), "reject query");
  CHECK(!dp_profile_normalize_server_url("https://dreamports.net#frag", out, sizeof out), "reject fragment");
  CHECK(!dp_profile_normalize_server_url("ftp://dreamports.net", out, sizeof out), "reject ftp");
  CHECK(!dp_profile_normalize_server_url("https://", out, sizeof out), "reject empty host");

  /* RFC 7636 Appendix B S256 test vector */
  const char *verifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";
  uint8_t digest[32];
  char challenge[64];
  dp_net_sha256(verifier, strlen(verifier), digest);
  CHECK(dp_net_base64url_encode(digest, sizeof digest, challenge, sizeof challenge) == 43u, "b64url len");
  CHECK(strcmp(challenge, "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM") == 0, "RFC 7636 S256 vector");

  CHECK(dp_net_consttime_eq("abc123", "abc123") == 1, "ct eq match");
  CHECK(dp_net_consttime_eq("abc123", "abc124") == 0, "ct eq diff");
  CHECK(dp_net_consttime_eq("abc123", "abc1234") == 0, "ct eq len diff");
  return 0;
}

static int test_auth_origin_and_archive_exclusion(const char *tmp_dir) {
  char prof_dir[4096];
  snprintf(prof_dir, sizeof prof_dir, "%s/sync_prof", tmp_dir);

  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  CHECK(p != NULL, "alloc profile");
  char err[256];
  CHECK(dp_profile_init(p, prof_dir, 1, err, sizeof err), err);
  CHECK(p->settings.sync_enabled == 0, "sync off by default");
  CHECK(strcmp(p->settings.server_url, "https://dreamports.net") == 0, "default server dreamports.net");

  dp_profile_auth auth;
  memset(&auth, 0, sizeof auth);
  snprintf(auth.server_url, sizeof auth.server_url, "https://dreamports.net");
  snprintf(auth.player_name, sizeof auth.player_name, "alice");
  snprintf(auth.token, sizeof auth.token, "dpa_SECRET_TOKEN_12345678901234567890123456");
  auth.expires_ms = 1800000000000LL;
  CHECK(dp_profile_save_auth(p, &auth, err, sizeof err), err);

#ifndef _WIN32
  struct stat st;
  CHECK(stat(p->auth_path, &st) == 0, "stat auth.tsv");
  CHECK((st.st_mode & 0777) == 0600, "auth.tsv mode 0600");
#endif

  dp_profile_auth loaded;
  CHECK(dp_profile_load_auth(p, &loaded, err, sizeof err), err);
  CHECK(strcmp(loaded.token, auth.token) == 0, "token roundtrip");
  CHECK(dp_sync_is_signed_in_for_server(&loaded, "https://dreamports.net/") == 1, "origin matches");
  CHECK(dp_sync_is_signed_in_for_server(&loaded, "https://other.example") == 0, "origin mismatch blocks token");

  /* Verify auth.tsv and secret token are NEVER exported in .dpprofile */
  char arch_path[4096];
  snprintf(arch_path, sizeof arch_path, "%s/test_sync.dpprofile", tmp_dir);
  dp_profile_archive_summary sum;
  CHECK(dp_profile_export(p, arch_path, &sum, err, sizeof err), err);

  FILE *af = fopen(arch_path, "rb");
  CHECK(af != NULL, "open exported archive");
  fseek(af, 0, SEEK_END);
  long asz = ftell(af);
  fseek(af, 0, SEEK_SET);
  CHECK(asz > 0 && asz < 1024 * 1024, "archive size sane");
  char *abuf = (char *)calloc(1u, (size_t)asz + 1u);
  CHECK(abuf != NULL, "alloc archive buf");
  CHECK(fread(abuf, 1u, (size_t)asz, af) == (size_t)asz, "read archive");
  fclose(af);
  for (long i = 0; i + 8 < asz; i++) {
    CHECK(memcmp(abuf + i, "auth.tsv", 8) != 0, "auth.tsv excluded from .dpprofile");
    CHECK(memcmp(abuf + i, "dpa_SECRET", 10) != 0, "token excluded from .dpprofile");
  }
  free(abuf);

  /* Export & verify offline-by-default zero-network guarantee */
  uint16_t dummy_port = 0;
  test_sock_t dummy_srv = listen_loopback_nonblock(&dummy_port);
  CHECK(dummy_srv != TEST_INVALID_SOCK, "dummy offline socket");
  snprintf(p->settings.server_url, sizeof p->settings.server_url, "http://127.0.0.1:%u", (unsigned)dummy_port);
  p->settings.sync_enabled = 0;

  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  CHECK(store != NULL, "alloc store");
  dp_achievements_init(store, p->achievements_path);
  dp_sync_result sres;
  CHECK(dp_sync_achievements(p, &loaded, store, &sres, err, sizeof err) == 1, "sync disabled returns 1");
  CHECK(sres.synced == 0, "zero sync performed when disabled");
  CHECK(dp_sync_send_unlock(p, &loaded, NULL, "sonic-advance", "first-ring", 1770000000000LL) == 0, "push disabled");

  test_sock_t unexpected = accept(dummy_srv, NULL, NULL);
  CHECK(unexpected == TEST_INVALID_SOCK, "sync_enabled=0 made zero TCP connections");
  t_sock_close(dummy_srv);

  dp_achievements_free(store);
  free(store);
  CHECK(dp_profile_clear_auth(p, err, sizeof err), err);
  free(p);
  return 0;
}

static int test_redirect_refusal_and_loopback(const char *tmp_dir) {
  (void)tmp_dir;
  uint16_t tgt_port = 0;
  test_sock_t tgt_srv = listen_loopback_nonblock(&tgt_port);
  CHECK(tgt_srv != TEST_INVALID_SOCK, "redirect target listener");

  /* Also verify dp_loopback_server skips /favicon.ico and completes /callback */
  uint16_t lb_port = 0;
  char err[256];
  dp_loopback_server *lb = dp_loopback_start(&lb_port, err, sizeof err);
  CHECK(lb != NULL && lb_port >= 1024u, "loopback start");

  test_sock_t c1 = connect_loopback(lb_port);
  CHECK(c1 != TEST_INVALID_SOCK, "connect favicon");
  const char *fav_req = "GET /favicon.ico HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  (void)send(c1, fav_req, (int)strlen(fav_req), 0);
  char resp[512];
  memset(resp, 0, sizeof resp);
  char code[64], state[64], cb_err[128];
  CHECK(dp_loopback_poll(lb, code, sizeof code, state, sizeof state, cb_err, sizeof cb_err) == 0, "ignore favicon");
  int r1 = recv(c1, resp, sizeof resp - 1u, 0);
  CHECK(r1 > 0 && strstr(resp, "404 Not Found") != NULL, "404 for favicon");
  t_sock_close(c1);

  test_sock_t c2 = connect_loopback(lb_port);
  CHECK(c2 != TEST_INVALID_SOCK, "connect callback");
  const char *cb_req = "GET /callback?code=CODE_42&state=STATE_99 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  (void)send(c2, cb_req, (int)strlen(cb_req), 0);
  CHECK(dp_loopback_poll(lb, code, sizeof code, state, sizeof state, cb_err, sizeof cb_err) == 1, "callback done");
  CHECK(strcmp(code, "CODE_42") == 0 && strcmp(state, "STATE_99") == 0, "parsed code/state");
  memset(resp, 0, sizeof resp);
  int r2 = recv(c2, resp, sizeof resp - 1u, 0);
  CHECK(r2 > 0 && strstr(resp, "200 OK") != NULL && strstr(resp, "Content-Security-Policy:") != NULL, "safe html reply");
  t_sock_close(c2);
  dp_loopback_close(lb);

  /* Redirect target listener remains untouched by local non-loopback http refusal check */
  dp_http_req bad_req;
  memset(&bad_req, 0, sizeof bad_req);
  bad_req.method = "GET";
  bad_req.server_url = "http://dreamports.net";
  bad_req.path_query = "/api/app/achievements";
  dp_http_res bad_res;
  CHECK(dp_http_request(&bad_req, &bad_res, err, sizeof err) == 0, "reject remote http");

  /* Verify redirect target socket never contacted */
  CHECK(accept(tgt_srv, NULL, NULL) == TEST_INVALID_SOCK, "target uncontacted");
  t_sock_close(tgt_srv);
  return 0;
}

static int run_check_redirect(const char *server_url) {
  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = server_url;
  req.path_query = "/redir";
  req.bearer_token = "dpa_DO_NOT_LEAK_ON_REDIRECT_1234567890123456";
  dp_http_res res;
  char err[256];
  if (!dp_http_request(&req, &res, err, sizeof err)) {
    fprintf(stderr, "redirect request failed: %s\n", err);
    return 1;
  }
  int status = res.status_code;
  dp_http_res_free(&res);
  return status == 302 ? 0 : 1;
}

static int test_json_parser_safety(const char *tmp_dir) {
  char ach_path[4096];
  snprintf(ach_path, sizeof ach_path, "%s/fuzz_ach.jsonl", tmp_dir);
  remove(ach_path);

  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  CHECK(store != NULL, "alloc store");
  dp_achievements_init(store, ach_path);
  char err[256];
  int pulled = 0;

  /* Valid payload + earliest timestamp merge */
  const char *j1 = "{\"saved\":1,\"achievements\":{\"sonic-advance\":{\"first-ring\":1770000500000,\"../evil\":100}}}";
  CHECK(dp_sync_merge_json_response(store, j1, strlen(j1), &pulled, err, sizeof err) == 1, "parse valid");
  CHECK(pulled == 1, "ignored ../evil and merged first-ring");
  int64_t ts = 0;
  CHECK(dp_achievements_earned_at(store, "sonic-advance", "first-ring", &ts) && ts == 1770000500000LL, "ts set");

  const char *j2 = "{\"achievements\":{\"sonic-advance\":{\"first-ring\":1770000100000}}}";
  CHECK(dp_sync_merge_json_response(store, j2, strlen(j2), &pulled, err, sizeof err) == 1, "parse earlier");
  CHECK(pulled == 1, "earlier timestamp wins");
  CHECK(dp_achievements_earned_at(store, "sonic-advance", "first-ring", &ts) && ts == 1770000100000LL, "earlier kept");

  /* Malformed / truncated / over-nested inputs rejected safely without crashing */
  const char *bad[] = {
    "",
    "{",
    "{\"achievements\":\"not-obj\"}",
    "{\"achievements\":{\"g\":{\"a\":\"nan\"}}}",
    "{\"achievements\":{\"g\":{\"a\":123}",
    "[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]"
  };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    CHECK(dp_sync_merge_json_response(store, bad[i], strlen(bad[i]), &pulled, err, sizeof err) == 0, "reject bad json");
  }

  dp_achievements_free(store);
  free(store);
  return 0;
}

/* --- Sending behind the game: a server of the test's own, answered when the test says so --------------------- */

/** Reads the next request into `req`, waiting at most `wait_ms` for one. Its connection, to be answered with
 *  answer_request, or TEST_INVALID_SOCK when none came. */
static test_sock_t next_request(test_sock_t server, char *req, size_t req_size, int wait_ms) {
  test_sock_t c = TEST_INVALID_SOCK;
  for (int waited = 0; c == TEST_INVALID_SOCK && waited <= wait_ms; waited += 5) {
    c = accept(server, NULL, NULL);
    if (c == TEST_INVALID_SOCK) sleep_ms(5);
  }
  if (c == TEST_INVALID_SOCK) return c;
#ifdef _WIN32
  u_long nb = 0UL;
  ioctlsocket(c, FIONBIO, &nb);
#else
  int fl = fcntl(c, F_GETFL, 0);
  if (fl >= 0) fcntl(c, F_SETFL, fl & ~O_NONBLOCK);
#endif
  size_t len = 0u;
  for (;;) {
    int n = (int)recv(c, req + len, (int)(req_size - 1u - len), 0);
    if (n <= 0) break;
    len += (size_t)n;
    req[len] = '\0';
    const char *head_end = strstr(req, "\r\n\r\n");
    if (!head_end) continue;
    const char *cl = strstr(req, "Content-Length: ");
    size_t body = cl && cl < head_end ? (size_t)strtoul(cl + 16, NULL, 10) : 0u;
    if (len >= (size_t)(head_end + 4 - req) + body || len + 1u >= req_size) break;
  }
  req[len] = '\0';
  return c;
}

static void answer_request(test_sock_t c, const char *status, const char *body) {
  char res[1024];
  int n = snprintf(res, sizeof res, "HTTP/1.1 %s\r\nContent-Type: application/json\r\nContent-Length: %u\r\nConnection: close\r\n\r\n%s",
                   status, (unsigned)strlen(body), body);
  (void)send(c, res, n, 0);
  t_sock_close(c);
}

static int64_t now_ms_wall(void) {
#ifdef _WIN32
  return (int64_t)GetTickCount64();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000L;
#endif
}

static int test_sending_behind(const char *tmp_dir) {
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  char *req = (char *)malloc(16384u);
  CHECK(p && store && req, "alloc");
  char dir[1024];
  snprintf(dir, sizeof dir, "%s/behind", tmp_dir);
  char err[256];
  CHECK(dp_profile_init(p, dir, 1, err, sizeof err) && dp_profile_load_settings(p, err, sizeof err), "a profile");
  uint16_t port = 0u;
  test_sock_t server = listen_loopback_nonblock(&port);
  CHECK(server != TEST_INVALID_SOCK, "a server");
  snprintf(p->settings.server_url, sizeof p->settings.server_url, "http://127.0.0.1:%u", (unsigned)port);
  dp_profile_auth auth;
  memset(&auth, 0, sizeof auth);
  snprintf(auth.server_url, sizeof auth.server_url, "%s", p->settings.server_url);
  snprintf(auth.player_name, sizeof auth.player_name, "made-up");
  snprintf(auth.token, sizeof auth.token, "dpa_madeupmadeup1");
  CHECK(dp_profile_save_auth(p, &auth, err, sizeof err), "a sign-in");
  dp_achievements_init(store, p->achievements_path);

  /* syncing off, nobody signed in, or not an unlock: nothing is sent */
  CHECK(dp_achievements_merge_unlock(store, "made-up", "one", 1770000000001LL, err, sizeof err) == 1, "one unlock");
  p->settings.sync_enabled = 0;
  CHECK(!dp_sync_send_unlock(p, &auth, store, "made-up", "one", 1770000000001LL), "off: no unlock");
  CHECK(!dp_sync_send_achievements(p, &auth, store), "off: no list");
  p->settings.sync_enabled = 1;
  dp_profile_auth nobody;
  memset(&nobody, 0, sizeof nobody);
  CHECK(!dp_sync_send_unlock(p, &nobody, store, "made-up", "one", 1770000000001LL), "signed out: no unlock");
  CHECK(!dp_sync_send_achievements(p, &nobody, store), "signed out: no list");
  CHECK(!dp_sync_send_unlock(p, &auth, store, "made-up", "Not An Id", 1770000000001LL), "not an unlock");
  CHECK(dp_sync_wait_sent(0), "nothing is being sent");
  CHECK(next_request(server, req, 16384u, 50) == TEST_INVALID_SOCK, "nothing arrived");

  /* the server doesn't answer: the game goes on, however many unlocks there are */
  int64_t from = now_ms_wall();
  CHECK(dp_sync_send_unlock(p, &auth, store, "made-up", "one", 1770000000001LL), "the first is on its way");
  test_sock_t first = next_request(server, req, 16384u, 5000);
  CHECK(first != TEST_INVALID_SOCK, "it arrived");
  CHECK(strstr(req, "POST /api/app/achievements ") == req, "where unlocks go");
  CHECK(strstr(req, "Bearer dpa_madeupmadeup1\r\n") != NULL, "with the sign-in");
  CHECK(strstr(req, "\r\n\r\n{\"game\":\"made-up\",\"earned\":{\"one\":1770000000001}}") != NULL, "one unlock's words");
  const char *more[] = { "two", "three", "four", "five" };
  for (int i = 0; i < 4; i++) {
    int64_t ts = 1770000000002LL + i;
    CHECK(dp_achievements_merge_unlock(store, "made-up", more[i], ts, err, sizeof err) == 1, "another unlock");
    CHECK(dp_sync_send_unlock(p, &auth, store, "made-up", more[i], ts), "another on its way");
  }
  CHECK(!dp_sync_take_answer(p, &auth, store), "no answer yet");
  CHECK(!dp_sync_wait_sent(60), "still being sent");
  CHECK(now_ms_wall() - from < 4000, "none of it waited for the server");

  /* a moment for what is still being sent lasts as long as was asked, though a Mac makes a nap of 10 ms last about 56 */
#ifdef __linux__
  CHECK(prctl(PR_SET_TIMERSLACK, 50000000UL) == 0, "naps as long as a Mac's");
#endif
  from = now_ms_wall();
  CHECK(!dp_sync_wait_sent(500), "still being sent");
  int64_t lasted = now_ms_wall() - from;
#ifdef __linux__
  CHECK(prctl(PR_SET_TIMERSLACK, 0UL) == 0, "naps as they were");
#endif
  if (lasted < 500 || lasted > 2000) fprintf(stderr, "half a second lasted %lld ms\n", (long long)lasted);
  CHECK(lasted >= 500 && lasted <= 2000, "half a second is half a second, or little more");

  /* it answers: the four that waited come as one list, and what the player has elsewhere is joined to the one here */
  answer_request(first, "200 OK", "{\"game\":\"made-up\",\"earned\":{},\"saved\":1}");
  test_sock_t second = next_request(server, req, 16384u, 5000);
  CHECK(second != TEST_INVALID_SOCK, "the list arrived");
  CHECK(strstr(req, "{\"games\":{\"made-up\":{\"one\":1770000000001,\"two\":1770000000002,\"three\":1770000000003,"
                    "\"four\":1770000000004,\"five\":1770000000005}}}") != NULL, "every unlock in one list");
  answer_request(second, "200 OK", "{\"saved\":4,\"achievements\":{\"elsewhere\":{\"six\":1770000000006}}}");
  CHECK(dp_sync_wait_sent(5000), "all sent");
  CHECK(next_request(server, req, 16384u, 50) == TEST_INVALID_SOCK, "and nothing more");
  CHECK(dp_sync_take_answer(p, &auth, store), "the list here gained one");
  CHECK(dp_achievements_earned_at(store, "elsewhere", "six", NULL), "the one from elsewhere");
  CHECK(!dp_sync_take_answer(p, &auth, store), "taken in once");

  /* an answer to an older sign-in says nothing about the one in use */
  CHECK(dp_sync_send_achievements(p, &auth, store), "a whole list");
  second = next_request(server, req, 16384u, 5000);
  CHECK(second != TEST_INVALID_SOCK, "it arrived");
  snprintf(auth.token, sizeof auth.token, "dpa_madeupmadeup2");
  answer_request(second, "401 Unauthorized", "{\"error\":\"no\"}");
  CHECK(dp_sync_wait_sent(5000), "answered");
  CHECK(!dp_sync_take_answer(p, &auth, store) && auth.token[0], "the new sign-in stays");

  /* syncing turned off with one waiting: it's never sent */
  CHECK(dp_sync_send_achievements(p, &auth, store), "one on its way");
  second = next_request(server, req, 16384u, 5000);
  CHECK(second != TEST_INVALID_SOCK, "it arrived");
  CHECK(dp_sync_send_achievements(p, &auth, store), "one waits");
  p->settings.sync_enabled = 0;
  CHECK(!dp_sync_take_answer(p, &auth, store), "nothing to take in");
  answer_request(second, "200 OK", "{\"saved\":0,\"achievements\":{\"elsewhere\":{\"seven\":1770000000007}}}");
  CHECK(dp_sync_wait_sent(5000), "the thread is done");
  CHECK(next_request(server, req, 16384u, 50) == TEST_INVALID_SOCK, "the one that waited never came");
  CHECK(!dp_sync_take_answer(p, &auth, store), "an answer after turning it off is dropped");
  CHECK(!dp_achievements_earned_at(store, "elsewhere", "seven", NULL), "and nothing of it stays");
  p->settings.sync_enabled = 1;

  /* a sign-in the site no longer takes is forgotten here too, and _ex reports revoked=1 */
  CHECK(dp_sync_send_unlock(p, &auth, store, "made-up", "one", 1770000000001LL), "one more unlock");
  second = next_request(server, req, 16384u, 5000);
  CHECK(second != TEST_INVALID_SOCK, "it arrived");
  answer_request(second, "401 Unauthorized", "{\"error\":\"no\"}");
  CHECK(dp_sync_wait_sent(5000), "answered");
  int revoked = 0;
  CHECK(!dp_sync_take_answer_ex(p, &auth, store, &revoked) && revoked == 1 && !auth.token[0], "signed out + revoked flag");
  FILE *f = fopen(p->auth_path, "rb");
  if (f) fclose(f);
  CHECK(!f, "and its file is gone");

  t_sock_close(server);
  dp_achievements_free(store);
  free(req);
  free(store);
  free(p);
  return 0;
}

#ifndef _WIN32
typedef struct progress_probe {
  int calls;
  uint64_t last_done;
  uint64_t last_total;
} progress_probe;

static void record_http_progress(uint64_t done, uint64_t total, void *ud) {
  progress_probe *pp = (progress_probe *)ud;
  if (!pp) return;
  pp->calls++;
  pp->last_done = done;
  pp->last_total = total;
}

typedef struct one_shot_http_server {
  test_sock_t listen_sock;
  const char *raw_response;
} one_shot_http_server;

static void *one_shot_http_thread(void *arg) {
  one_shot_http_server *s = (one_shot_http_server *)arg;
  char req[2048];
  test_sock_t c = next_request(s->listen_sock, req, sizeof req, 5000);
  if (c != TEST_INVALID_SOCK) {
    size_t len = strlen(s->raw_response);
    (void)send(c, s->raw_response, len, 0);
    t_sock_close(c);
  }
  return NULL;
}
#endif

static int test_http_hardening_and_sync_modes(const char *tmp_dir) {
  char err[256];
  CHECK(dp_sync_default_label() != NULL && dp_sync_default_label()[0] != '\0', "default device label non-empty");

  /* 1. Loopback flow carries a 10-minute expiry and expires cleanly */
  dp_sync_flow *flow = (dp_sync_flow *)calloc(1u, sizeof *flow);
  CHECK(flow != NULL, "alloc flow");
  CHECK(dp_sync_begin_loopback(flow, "https://dreamports.net", err, sizeof err), "begin loopback");
  int64_t now = dp_net_clock_ms();
  CHECK(flow->expires_ms > now + 500000 && flow->expires_ms <= now + 610000, "loopback 10m expiry");
  flow->expires_ms = now - 1;
  char got_code[64];
  CHECK(dp_sync_poll_loopback_code(flow, got_code, sizeof got_code, err, sizeof err) < 0, "expired loopback fails");
  dp_sync_flow_cancel(flow);
  free(flow);

  /* 2. Cooperative pre-set cancel_flag stops dp_http_request immediately */
  volatile int cancel = 1;
  dp_http_req creq;
  dp_http_res cres;
  memset(&creq, 0, sizeof creq);
  memset(&cres, 0, sizeof cres);
  creq.method = "GET";
  creq.server_url = "http://127.0.0.1:9";
  creq.path_query = "/never";
  creq.timeout_ms = 2000;
  creq.cancel_flag = &cancel;
  CHECK(dp_http_request(&creq, &cres, err, sizeof err) == 0, "pre-canceled request fails cleanly");

#ifndef _WIN32
  /* 3. Truncated Content-Length fails cleanly instead of returning 1 */
  uint16_t port = 0u;
  test_sock_t srv = listen_loopback_nonblock(&port);
  CHECK(srv != TEST_INVALID_SOCK, "listen trunc");
  char origin[64];
  snprintf(origin, sizeof origin, "http://127.0.0.1:%u", (unsigned)port);
  one_shot_http_server job = {
    srv,
    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 100\r\nConnection: close\r\n\r\n{\"short\":1}"
  };
  pthread_t th;
  CHECK(pthread_create(&th, NULL, one_shot_http_thread, &job) == 0, "spawn trunc server");
  dp_http_req req;
  dp_http_res res;
  memset(&req, 0, sizeof req);
  memset(&res, 0, sizeof res);
  req.method = "GET";
  req.server_url = origin;
  req.path_query = "/trunc";
  req.timeout_ms = 3000;
  int ok_trunc = dp_http_request(&req, &res, err, sizeof err);
  pthread_join(th, NULL);
  dp_http_res_free(&res);
  CHECK(ok_trunc == 0, "truncated body must fail");

  /* 4. Captive-portal HTML 200 rejected on JSON endpoint, accepted when Accept: text/html */
  job.raw_response =
    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: 27\r\nConnection: close\r\n\r\n"
    "<html>Sign in to WiFi</html>";
  CHECK(pthread_create(&th, NULL, one_shot_http_thread, &job) == 0, "spawn captive json");
  memset(&req, 0, sizeof req);
  memset(&res, 0, sizeof res);
  req.method = "GET";
  req.server_url = origin;
  req.path_query = "/api/test";
  req.timeout_ms = 3000;
  int ok_captive = dp_http_request(&req, &res, err, sizeof err);
  pthread_join(th, NULL);
  dp_http_res_free(&res);
  CHECK(ok_captive == 0, "captive-portal HTML rejected for JSON endpoint");

  CHECK(pthread_create(&th, NULL, one_shot_http_thread, &job) == 0, "spawn captive html");
  progress_probe pp;
  memset(&pp, 0, sizeof pp);
  req.accept = "text/html";
  req.on_progress = record_http_progress;
  req.progress_userdata = &pp;
  int ok_html = dp_http_request(&req, &res, err, sizeof err);
  pthread_join(th, NULL);
  dp_http_res_free(&res);
  CHECK(ok_html == 1 && pp.calls > 0 && pp.last_done == 27u && pp.last_total == 27u,
        "text/html accepted and progress callback invoked");

  /* 5. In-memory sync mode (store->path[0] == '\0') never writes achievements.jsonl or wipes auth.tsv on disk */
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_achievements_store *mem_store = (dp_achievements_store *)calloc(1u, sizeof *mem_store);
  CHECK(p && mem_store, "alloc mem sync");
  char dir[1024];
  snprintf(dir, sizeof dir, "%s/mem_sync", tmp_dir);
  CHECK(dp_profile_init(p, dir, 1, err, sizeof err), "init mem_sync profile");
  snprintf(p->settings.server_url, sizeof p->settings.server_url, "%s", origin);
  p->settings.sync_enabled = 1;
  dp_profile_auth auth;
  memset(&auth, 0, sizeof auth);
  snprintf(auth.server_url, sizeof auth.server_url, "%s", origin);
  snprintf(auth.player_name, sizeof auth.player_name, "worker");
  snprintf(auth.token, sizeof auth.token, "dpa_memtesttoken123456");
  CHECK(dp_profile_save_auth(p, &auth, err, sizeof err), "seed auth.tsv");
  dp_achievements_init(mem_store, NULL); /* in-memory only */

  job.raw_response =
    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 54\r\nConnection: close\r\n\r\n"
    "{\"saved\":0,\"achievements\":{\"g1\":{\"a1\":1770000000111}}}";
  CHECK(pthread_create(&th, NULL, one_shot_http_thread, &job) == 0, "spawn mem sync 200");
  dp_sync_result sres;
  int sync_ok = dp_sync_achievements(p, &auth, mem_store, &sres, err, sizeof err);
  pthread_join(th, NULL);
  CHECK(sync_ok == 1 && sres.synced == 1 && dp_achievements_earned_at(mem_store, "g1", "a1", NULL),
        "in-memory sync merged remote unlock");
  FILE *ach_chk = fopen(p->achievements_path, "rb");
  if (ach_chk) fclose(ach_chk);
  CHECK(ach_chk == NULL, "in-memory sync did not write achievements.jsonl on disk");

  /* In-memory sync on 401 clears in-memory auth without deleting auth.tsv on disk */
  job.raw_response =
    "HTTP/1.1 401 Unauthorized\r\nContent-Type: application/json\r\nContent-Length: 14\r\nConnection: close\r\n\r\n"
    "{\"error\":\"no\"}";
  CHECK(pthread_create(&th, NULL, one_shot_http_thread, &job) == 0, "spawn mem sync 401");
  int sync_401 = dp_sync_achievements(p, &auth, mem_store, &sres, err, sizeof err);
  pthread_join(th, NULL);
  CHECK(sync_401 == 0 && auth.token[0] == '\0', "in-memory sync 401 cleared in-memory auth");
  FILE *auth_chk = fopen(p->auth_path, "rb");
  CHECK(auth_chk != NULL, "in-memory sync 401 left auth.tsv untouched for main thread");
  fclose(auth_chk);

  dp_achievements_free(mem_store);
  free(mem_store);
  free(p);
  t_sock_close(srv);
#else
  (void)tmp_dir;
#endif
  return 0;
}

static int run_e2e_loopback(const char *prof_dir, const char *server_url) {
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_profile_auth *auth = (dp_profile_auth *)calloc(1u, sizeof *auth);
  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  dp_sync_flow *flow = (dp_sync_flow *)calloc(1u, sizeof *flow);
  if (!p || !auth || !store || !flow) return 1;

  char err[256];
  if (!dp_profile_init(p, prof_dir, 1, err, sizeof err) ||
      !dp_profile_load_settings(p, err, sizeof err) ||
      !dp_profile_normalize_server_url(server_url, p->settings.server_url, sizeof p->settings.server_url)) {
    fprintf(stderr, "init failed: %s\n", err);
    return 1;
  }
  dp_achievements_init(store, p->achievements_path);
  (void)dp_achievements_load(store, p->achievements_path, err, sizeof err);

  if (!dp_sync_begin_loopback(flow, p->settings.server_url, err, sizeof err)) {
    fprintf(stderr, "begin loopback failed: %s\n", err);
    return 1;
  }
  printf("OPEN_URL=%s\n", flow->open_url);
  fflush(stdout);

  int rc = 1;
  for (int i = 0; i < 600; i++) {
    dp_sync_result sres;
    int pr = dp_sync_poll_loopback(flow, p, auth, store, &sres, err, sizeof err);
    if (pr > 0) {
      printf("SIGNED_IN=%s PULLED=%d\n", auth->player_name, sres.pulled_count);
      rc = 0;
      break;
    }
    if (pr < 0) {
      fprintf(stderr, "poll loopback failed: %s\n", err);
      break;
    }
    sleep_ms(20);
  }
  dp_sync_flow_cancel(flow);
  dp_achievements_free(store);
  free(flow);
  free(store);
  free(auth);
  free(p);
  return rc;
}

static int run_e2e_device(const char *prof_dir, const char *server_url) {
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_profile_auth *auth = (dp_profile_auth *)calloc(1u, sizeof *auth);
  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  dp_sync_flow *flow = (dp_sync_flow *)calloc(1u, sizeof *flow);
  if (!p || !auth || !store || !flow) return 1;

  char err[256];
  if (!dp_profile_init(p, prof_dir, 1, err, sizeof err) ||
      !dp_profile_load_settings(p, err, sizeof err) ||
      !dp_profile_normalize_server_url(server_url, p->settings.server_url, sizeof p->settings.server_url)) {
    fprintf(stderr, "init failed: %s\n", err);
    return 1;
  }
  dp_achievements_init(store, p->achievements_path);
  (void)dp_achievements_load(store, p->achievements_path, err, sizeof err);

  int64_t sim_ms = 0;
  if (!dp_sync_begin_device(flow, p->settings.server_url, sim_ms, err, sizeof err)) {
    fprintf(stderr, "begin device failed: %s\n", err);
    return 1;
  }
  printf("USER_CODE=%s\nVERIFY_URL=%s\n", flow->user_code, flow->open_url);
  fflush(stdout);

  int rc = 1;
  for (int i = 0; i < 200; i++) {
    sim_ms += 2000;
    dp_sync_result sres;
    int pr = dp_sync_poll_device(flow, sim_ms, p, auth, store, &sres, err, sizeof err);
    if (pr > 0) {
      printf("SIGNED_IN=%s PULLED=%d\n", auth->player_name, sres.pulled_count);
      rc = 0;
      break;
    }
    if (pr < 0) {
      fprintf(stderr, "poll device failed: %s\n", err);
      break;
    }
    sleep_ms(25);
  }
  dp_sync_flow_cancel(flow);
  dp_achievements_free(store);
  free(flow);
  free(store);
  free(auth);
  free(p);
  return rc;
}

/** Sends one unlock behind, as a game does, then the whole list, as the way back to the menu does, from a profile that
 *  is signed in already, and prints what the list here gained. */
static int run_e2e_behind(const char *prof_dir, const char *server_url, const char *game, const char *id) {
  dp_profile *p = (dp_profile *)calloc(1u, sizeof *p);
  dp_profile_auth *auth = (dp_profile_auth *)calloc(1u, sizeof *auth);
  dp_achievements_store *store = (dp_achievements_store *)calloc(1u, sizeof *store);
  CHECK(p && auth && store, "alloc");
  char err[256];
  CHECK(dp_profile_init(p, prof_dir, 1, err, sizeof err) && dp_profile_load_settings(p, err, sizeof err) &&
          dp_profile_normalize_server_url(server_url, p->settings.server_url, sizeof p->settings.server_url) &&
          dp_profile_load_auth(p, auth, err, sizeof err),
        "a profile that is signed in");
  p->settings.sync_enabled = 1;
  dp_achievements_init(store, p->achievements_path);
  CHECK(dp_achievements_load(store, p->achievements_path, err, sizeof err), "its list");
  uint32_t before = store->count;
  CHECK(dp_achievements_merge_unlock(store, game, id, 1770000500000LL, err, sizeof err) == 1, "one unlock");
  CHECK(dp_sync_send_unlock(p, auth, store, game, id, 1770000500000LL) && dp_sync_wait_sent(10000), "the unlock went");
  printf("SENT_ONE=%d\n", dp_sync_take_answer(p, auth, store));
  CHECK(dp_sync_send_achievements(p, auth, store) && dp_sync_wait_sent(10000), "the list went");
  int gained = dp_sync_take_answer(p, auth, store);
  printf("SENT_LIST=%d GAINED=%u SIGNED_IN=%d\n", gained, store->count - before - 1u, auth->token[0] != 0);
  dp_achievements_free(store);
  free(store);
  free(auth);
  free(p);
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    if (test_url_normalization_and_pkce() != 0) return 1;
    if (test_auth_origin_and_archive_exclusion(argv[2]) != 0) return 1;
    if (test_redirect_refusal_and_loopback(argv[2]) != 0) return 1;
    if (test_json_parser_safety(argv[2]) != 0) return 1;
    if (test_sending_behind(argv[2]) != 0) return 1;
    if (test_http_hardening_and_sync_modes(argv[2]) != 0) return 1;
    printf("sync tests passed\n");
    return 0;
  }
  if (argc >= 4 && strcmp(argv[1], "--e2e-loopback") == 0) {
    return run_e2e_loopback(argv[2], argv[3]);
  }
  if (argc >= 4 && strcmp(argv[1], "--e2e-device") == 0) {
    return run_e2e_device(argv[2], argv[3]);
  }
  if (argc >= 6 && strcmp(argv[1], "--e2e-behind") == 0) {
    return run_e2e_behind(argv[2], argv[3], argv[4], argv[5]);
  }
  if (argc >= 3 && strcmp(argv[1], "--check-redirect") == 0) {
    return run_check_redirect(argv[2]);
  }
  fprintf(stderr, "Usage: test_sync --self-test <dir> | --e2e-loopback <dir> <url> | --e2e-device <dir> <url> | --e2e-behind <dir> <url> <game> <id> | --check-redirect <url>\n");
  return 2;
}
