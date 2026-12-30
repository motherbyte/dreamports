/*
 * Portable pure-C11 HTTPS client, non-blocking 127.0.0.1 loopback HTTP
 * callback listener, and PKCE crypto helpers. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "net.h"
#include "profile.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdatomic.h>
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
#include <winhttp.h>
#include <bcrypt.h>
#include <process.h>
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif
typedef SOCKET dp_sock_t;
#define DP_INVALID_SOCK INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
typedef int dp_sock_t;
#define DP_INVALID_SOCK (-1)
#endif

#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/random.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#elif defined(__APPLE__)
#include <curl/curl.h>
#endif

static dp_net_android_http_fn g_android_http_fn = NULL;

void dp_net_set_android_http_fn(dp_net_android_http_fn fn) {
  g_android_http_fn = fn;
}

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

/* --- Crypto & Encoding Helpers ------------------------------------------------------------ */

int dp_net_random_bytes(uint8_t *out, size_t len) {
  if (!out && len > 0u) return 0;
  if (len == 0u) return 1;
#if defined(_WIN32)
  return BCryptGenRandom(NULL, out, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#elif defined(__APPLE__) || defined(__ANDROID__)
  arc4random_buf(out, len);
  return 1;
#else
  size_t off = 0u;
  while (off < len) {
    ssize_t got = getrandom(out + off, len - off, 0);
    if (got > 0) {
      off += (size_t)got;
      continue;
    }
    if (got < 0 && errno == EINTR) continue;
    if (got < 0 && errno == ENOSYS) {
      FILE *f = fopen("/dev/urandom", "rb");
      if (!f) return 0;
      size_t r = fread(out + off, 1, len - off, f);
      fclose(f);
      return r == len - off;
    }
    return 0;
  }
  return 1;
#endif
}

static uint32_t rotr32(uint32_t v, unsigned n) {
  return (v >> n) | (v << (32u - n));
}

void dp_net_sha256(const void *data, size_t len, uint8_t out_digest[32]) {
  static const uint32_t K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
  };
  uint32_t h[8] = {
    0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
  };

  const uint8_t *src = (const uint8_t *)data;
  uint64_t bit_len = (uint64_t)len * 8ULL;
  size_t total_blocks = (len + 9u + 63u) / 64u;

  uint8_t block[64];
  uint32_t w[64];
  for (size_t blk = 0u; blk < total_blocks; blk++) {
    memset(block, 0, sizeof block);
    size_t base = blk * 64u;
    if (base < len) {
      size_t take = len - base;
      if (take > 64u) take = 64u;
      memcpy(block, src + base, take);
      if (take < 64u) block[take] = 0x80u;
    } else if (base == len) {
      block[0] = 0x80u;
    }
    if (blk + 1u == total_blocks) {
      for (int i = 0; i < 8; i++) {
        block[56 + i] = (uint8_t)(bit_len >> (56 - i * 8));
      }
    }

    for (int i = 0; i < 16; i++) {
      w[i] = ((uint32_t)block[i * 4] << 24) |
             ((uint32_t)block[i * 4 + 1] << 16) |
             ((uint32_t)block[i * 4 + 2] << 8) |
             (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = rotr32(w[i - 15], 7u) ^ rotr32(w[i - 15], 18u) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr32(w[i - 2], 17u) ^ rotr32(w[i - 2], 19u) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t S1 = rotr32(e, 6u) ^ rotr32(e, 11u) ^ rotr32(e, 25u);
      uint32_t ch = (e & f) ^ ((~e) & g);
      uint32_t t1 = hh + S1 + ch + K[i] + w[i];
      uint32_t S0 = rotr32(a, 2u) ^ rotr32(a, 13u) ^ rotr32(a, 22u);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + maj;
      hh = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
  }

  for (int i = 0; i < 8; i++) {
    out_digest[i * 4] = (uint8_t)(h[i] >> 24);
    out_digest[i * 4 + 1] = (uint8_t)(h[i] >> 16);
    out_digest[i * 4 + 2] = (uint8_t)(h[i] >> 8);
    out_digest[i * 4 + 3] = (uint8_t)h[i];
  }
}

size_t dp_net_base64url_encode(const uint8_t *in, size_t len, char *out, size_t out_size) {
  static const char B64URL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  if (!out || out_size == 0u || (!in && len > 0u)) return 0u;
  size_t need = ((len + 2u) / 3u) * 4u + 1u;
  if (len % 3u == 1u) need -= 2u;
  else if (len % 3u == 2u) need -= 1u;
  if (need > out_size) {
    out[0] = '\0';
    return 0u;
  }

  size_t o = 0u;
  size_t i = 0u;
  while (i + 3u <= len) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1u] << 8) | (uint32_t)in[i + 2u];
    out[o++] = B64URL[(v >> 18) & 63u];
    out[o++] = B64URL[(v >> 12) & 63u];
    out[o++] = B64URL[(v >> 6) & 63u];
    out[o++] = B64URL[v & 63u];
    i += 3u;
  }
  size_t rem = len - i;
  if (rem == 1u) {
    uint32_t v = (uint32_t)in[i] << 16;
    out[o++] = B64URL[(v >> 18) & 63u];
    out[o++] = B64URL[(v >> 12) & 63u];
  } else if (rem == 2u) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1u] << 8);
    out[o++] = B64URL[(v >> 18) & 63u];
    out[o++] = B64URL[(v >> 12) & 63u];
    out[o++] = B64URL[(v >> 6) & 63u];
  }
  out[o] = '\0';
  return o;
}

int dp_net_url_encode(const char *in, char *out, size_t out_size) {
  static const char HEX[] = "0123456789ABCDEF";
  if (!in || !out || out_size == 0u) return 0;
  size_t o = 0u;
  for (const unsigned char *p = (const unsigned char *)in; *p; p++) {
    unsigned char c = *p;
    int unreserved = isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~';
    if (unreserved) {
      if (o + 2u > out_size) return 0;
      out[o++] = (char)c;
    } else {
      if (o + 4u > out_size) return 0;
      out[o++] = '%';
      out[o++] = HEX[(c >> 4) & 0xFu];
      out[o++] = HEX[c & 0xFu];
    }
  }
  out[o] = '\0';
  return 1;
}

int dp_net_consttime_eq(const char *a, const char *b) {
  if (!a || !b) return 0;
  size_t la = strlen(a);
  size_t lb = strlen(b);
  volatile unsigned char diff = (unsigned char)(la != lb ? 1u : 0u);
  size_t n = la < lb ? la : lb;
  for (size_t i = 0u; i < n; i++) {
    diff = (unsigned char)(diff | ((unsigned char)a[i] ^ (unsigned char)b[i]));
  }
  return diff == 0u ? 1 : 0;
}

/* --- Socket Helpers & Origin Parsing ------------------------------------------------------ */

#ifdef _WIN32
static int s_sockets_ready;

static BOOL CALLBACK start_sockets(PINIT_ONCE once, PVOID param, PVOID *context) {
  (void)once;
  (void)param;
  (void)context;
  WSADATA wsa;
  s_sockets_ready = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
  return TRUE;
}
#endif

/* once, whichever thread asks first: a request can be on its way behind the menu while another starts */
static int ensure_net_init(void) {
#ifdef _WIN32
  static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
  (void)InitOnceExecuteOnce(&once, start_sockets, NULL, NULL);
  return s_sockets_ready;
#else
  return 1;
#endif
}

static void sock_close(dp_sock_t s) {
  if (s == DP_INVALID_SOCK) return;
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
}

static int sock_set_nonblock(dp_sock_t s, int nb) {
#ifdef _WIN32
  u_long mode = nb ? 1UL : 0UL;
  return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
  int flags = fcntl(s, F_GETFL, 0);
  if (flags < 0) return 0;
  if (nb) flags |= O_NONBLOCK;
  else flags &= ~O_NONBLOCK;
  return fcntl(s, F_SETFL, flags) == 0;
#endif
}

static void sock_set_timeouts(dp_sock_t s, int timeout_ms) {
#ifdef _WIN32
  DWORD tv = (DWORD)(timeout_ms > 0 ? timeout_ms : DP_NET_DEFAULT_TIMEOUT_MS);
  (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
  (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof tv);
#else
  int ms = timeout_ms > 0 ? timeout_ms : DP_NET_DEFAULT_TIMEOUT_MS;
  struct timeval tv;
  tv.tv_sec = ms / 1000;
  tv.tv_usec = (ms % 1000) * 1000;
  (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

static int split_origin(const char *norm_origin, int *out_https, char *out_host, size_t host_sz, int *out_port) {
  if (!norm_origin || !out_https || !out_host || !out_port) return 0;
  const char *rest = NULL;
  if (strncmp(norm_origin, "https://", 8) == 0) {
    *out_https = 1;
    rest = norm_origin + 8;
    *out_port = 443;
  } else if (strncmp(norm_origin, "http://", 7) == 0) {
    *out_https = 0;
    rest = norm_origin + 7;
    *out_port = 80;
  } else {
    return 0;
  }
  const char *colon = strchr(rest, ':');
  size_t hlen = colon ? (size_t)(colon - rest) : strlen(rest);
  if (hlen == 0u || hlen >= host_sz) return 0;
  memcpy(out_host, rest, hlen);
  out_host[hlen] = '\0';
  if (colon) *out_port = atoi(colon + 1);
  return *out_port > 0 && *out_port <= 65535;
}

static int valid_path_query(const char *pq) {
  if (!pq || pq[0] != '/') return 0;
  if (pq[1] == '/') return 0;
  size_t len = strlen(pq);
  if (len >= 4096u) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char ch = (unsigned char)pq[i];
    if (ch <= 0x20u || ch == 0x7Fu || ch == '#') return 0;
  }
  return 1;
}

static int valid_token_header(const char *tok) {
  if (!tok) return 1;
  size_t len = strlen(tok);
  if (len == 0u || len >= 256u) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char ch = (unsigned char)tok[i];
    if (ch <= 0x20u || ch == 0x7Fu) return 0;
  }
  return 1;
}

typedef struct dyn_buf {
  char *data;
  size_t len;
  size_t cap;
} dyn_buf;

static int buf_append(dyn_buf *b, const void *src, size_t n, size_t max_cap) {
  if (n > max_cap || b->len > max_cap - n) return 0;
  size_t need = b->len + n + 1u;
  if (need > b->cap) {
    size_t ncap = b->cap ? b->cap : 4096u;
    while (ncap < need) {
      if (ncap > max_cap / 2u + 65536u) ncap = need;
      else ncap *= 2u;
    }
    char *nb = (char *)realloc(b->data, ncap);
    if (!nb) return 0;
    b->data = nb;
    b->cap = ncap;
  }
  if (n > 0u) memcpy(b->data + b->len, src, n);
  b->len += n;
  b->data[b->len] = '\0';
  return 1;
}

typedef struct http_io_ctx {
  dp_sock_t sock;
#if defined(__linux__) && !defined(__ANDROID__)
  SSL *ssl;
#endif
  const dp_http_req *req;
  uint64_t hard_deadline_ms;
  uint64_t idle_timeout_ms;
  uint64_t last_activity_ms;
} http_io_ctx;

static int req_canceled(const dp_http_req *req) {
  return (req && req->cancel_flag && *req->cancel_flag != 0) ? 1 : 0;
}

static int io_remaining_ms(const http_io_ctx *ctx) {
  uint64_t now = dp_net_clock_ms();
  uint64_t deadline = ctx->hard_deadline_ms;
  if (ctx->idle_timeout_ms > 0u) {
    uint64_t idle_dl = ctx->last_activity_ms + ctx->idle_timeout_ms;
    if (idle_dl < deadline) deadline = idle_dl;
  }
  if (now >= deadline) return 0;
  uint64_t rem = deadline - now;
  return rem > (uint64_t)INT_MAX ? INT_MAX : (int)rem;
}

static int wait_sock_ready(dp_sock_t s, int want_write, const http_io_ctx *ctx, char *err, size_t err_size) {
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return 0;
    }
    int rem = io_remaining_ms(ctx);
    if (rem <= 0) {
      set_err(err, err_size, "Network operation timed out.");
      return 0;
    }
    int slice = (ctx->req && ctx->req->cancel_flag && rem > 100) ? 100 : rem;
#ifdef _WIN32
    WSAPOLLFD pfd;
    memset(&pfd, 0, sizeof pfd);
    pfd.fd = s;
    pfd.events = want_write ? POLLWRNORM : POLLRDNORM;
    int n = WSAPoll(&pfd, 1, slice);
    if (n > 0) return 1;
    if (n == 0) continue;
    set_err(err, err_size, "Network poll failed.");
    return 0;
#else
    struct pollfd pfd;
    pfd.fd = s;
    pfd.events = want_write ? POLLOUT : POLLIN;
    pfd.revents = 0;
    int n = poll(&pfd, 1, slice);
    if (n > 0) return 1;
    if (n == 0) continue;
    if (errno == EINTR) continue;
    set_err(err, err_size, "Network poll failed.");
    return 0;
#endif
  }
}

static dp_sock_t tcp_connect_host(
  const char *host,
  int port,
  const http_io_ctx *deadline_ctx,
  char *err,
  size_t err_size
) {
  /* the fallback message below is written only when nothing more precise was, so start from nothing */
  if (err && err_size) err[0] = '\0';
  if (req_canceled(deadline_ctx->req)) {
    set_err(err, err_size, "Request cancelled.");
    return DP_INVALID_SOCK;
  }
  if (!ensure_net_init()) {
    set_err(err, err_size, "Failed initializing network sockets.");
    return DP_INVALID_SOCK;
  }
  char port_str[16];
  snprintf(port_str, sizeof port_str, "%d", port);

  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
    set_err(err, err_size, "Could not resolve server address.");
    return DP_INVALID_SOCK;
  }

  dp_sock_t sock = DP_INVALID_SOCK;
  char last_wait_err[128];
  last_wait_err[0] = '\0';
  for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
    if (req_canceled(deadline_ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      break;
    }
    if (io_remaining_ms(deadline_ctx) <= 0) {
      set_err(err, err_size, "Could not connect to server (timed out).");
      break;
    }
    dp_sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s == DP_INVALID_SOCK) continue;
#ifdef SO_NOSIGPIPE
    {
      int one = 1;
      (void)setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
    }
#endif
    (void)sock_set_nonblock(s, 1);

    int rc = connect(s, ai->ai_addr, (int)ai->ai_addrlen);
    int connected = (rc == 0);
    if (!connected) {
#ifdef _WIN32
      int werr = WSAGetLastError();
      int pending = (werr == WSAEWOULDBLOCK || werr == WSAEINPROGRESS);
#else
      int pending = (errno == EINPROGRESS || errno == EINTR);
#endif
      if (pending) {
        if (wait_sock_ready(s, 1, deadline_ctx, last_wait_err, sizeof last_wait_err)) {
          int soerr = 0;
          socklen_t slen = (socklen_t)sizeof soerr;
          if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&soerr, &slen) == 0 && soerr == 0) {
            connected = 1;
          }
        } else if (req_canceled(deadline_ctx->req)) {
          sock_close(s);
          set_err(err, err_size, "Request cancelled.");
          break;
        }
      }
    }
    if (connected) {
      sock = s;
      break;
    }
    sock_close(s);
  }
  freeaddrinfo(res);

  if (sock == DP_INVALID_SOCK && (!err || !err[0])) {
    set_err(err, err_size, last_wait_err[0] ? last_wait_err : "Could not connect to server.");
  }
  return sock;
}

typedef int (*http_write_fn)(void *ctx, const char *buf, size_t len, char *err, size_t err_size);
typedef int (*http_read_fn)(void *ctx, char *buf, size_t cap, char *err, size_t err_size);

static int sock_write_cb(void *ctx, const char *buf, size_t len) {
  dp_sock_t s = *(dp_sock_t *)ctx;
#ifdef _WIN32
  int n = send(s, buf, (int)len, 0);
  return n > 0 ? n : -1;
#else
  int flags = 0;
#ifdef MSG_NOSIGNAL
  flags = MSG_NOSIGNAL;
#endif
  ssize_t n = send(s, buf, len, flags);
  if (n < 0 && errno == EINTR) return 0;
  return n >= 0 ? (int)n : -1;
#endif
}

static int sock_read_cb(void *ctx, char *buf, size_t cap) {
  dp_sock_t s = *(dp_sock_t *)ctx;
#ifdef _WIN32
  int n = recv(s, buf, (int)cap, 0);
  return n;
#else
  ssize_t n = recv(s, buf, cap, 0);
  if (n < 0 && errno == EINTR) return -2;
  return (int)n;
#endif
}

static int http_io_write_plain(void *vctx, const char *buf, size_t len, char *err, size_t err_size) {
  http_io_ctx *ctx = (http_io_ctx *)vctx;
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return -1;
    }
#ifdef _WIN32
    int n = send(ctx->sock, buf, (int)len, 0);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return n;
    }
    if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
      if (!wait_sock_ready(ctx->sock, 1, ctx, err, err_size)) return -1;
      continue;
    }
    return -1;
#else
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    ssize_t n = send(ctx->sock, buf, len, flags);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return (int)n;
    }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      if (!wait_sock_ready(ctx->sock, 1, ctx, err, err_size)) return -1;
      continue;
    }
    return -1;
#endif
  }
}

static int http_io_read_plain(void *vctx, char *buf, size_t cap, char *err, size_t err_size) {
  http_io_ctx *ctx = (http_io_ctx *)vctx;
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return -1;
    }
#ifdef _WIN32
    int n = recv(ctx->sock, buf, (int)cap, 0);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return n;
    }
    if (n == 0) return 0;
    if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
      if (!wait_sock_ready(ctx->sock, 0, ctx, err, err_size)) return -1;
      continue;
    }
    return -1;
#else
    ssize_t n = recv(ctx->sock, buf, cap, 0);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return (int)n;
    }
    if (n == 0) return 0;
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      if (!wait_sock_ready(ctx->sock, 0, ctx, err, err_size)) return -1;
      continue;
    }
    return -1;
#endif
  }
}

static const char *find_nocase_substr(const char *hay, size_t hay_len, const char *needle) {
  size_t nlen = strlen(needle);
  if (nlen == 0u || hay_len < nlen) return NULL;
  for (size_t i = 0u; i + nlen <= hay_len; i++) {
    size_t j = 0u;
    while (j < nlen && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
    if (j == nlen) return hay + i;
  }
  return NULL;
}

static int is_redirect_status(int status);

static int decode_chunked_body(const char *src, size_t src_len, size_t max_resp, dyn_buf *out) {
  size_t pos = 0u;
  for (;;) {
    const char *crlf = NULL;
    for (size_t i = pos; i + 1u < src_len; i++) {
      if (src[i] == '\r' && src[i + 1u] == '\n') {
        crlf = src + i;
        break;
      }
    }
    if (!crlf) return 0;
    size_t line_len = (size_t)(crlf - (src + pos));
    if (line_len == 0u || line_len >= 64u) return 0;

    size_t chunk_sz = 0u;
    int digits = 0;
    for (size_t i = 0u; i < line_len; i++) {
      char c = src[pos + i];
      if (c == ';') break;
      if (c >= '0' && c <= '9') chunk_sz = (chunk_sz << 4) | (size_t)(c - '0');
      else if (c >= 'a' && c <= 'f') chunk_sz = (chunk_sz << 4) | (size_t)(10 + c - 'a');
      else if (c >= 'A' && c <= 'F') chunk_sz = (chunk_sz << 4) | (size_t)(10 + c - 'A');
      else return 0;
      digits++;
      if (chunk_sz > max_resp) return 0;
    }
    if (!digits) return 0;
    pos = (size_t)(crlf - src) + 2u;

    if (chunk_sz == 0u) return 1;
    if (pos + chunk_sz + 2u > src_len) return 0;
    if (!buf_append(out, src + pos, chunk_sz, max_resp)) return 0;
    pos += chunk_sz;
    if (src[pos] != '\r' || src[pos + 1u] != '\n') return 0;
    pos += 2u;
  }
}

static void extract_header_value(const char *hdr_data, size_t hdr_len, const char *hdr_needle, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (!hdr_data || hdr_len == 0u || !hdr_needle) return;
  size_t nlen = strlen(hdr_needle);
  const char *loc = find_nocase_substr(hdr_data, hdr_len, hdr_needle);
  if (!loc) return;
  const char *val = loc + nlen;
  const char *end = hdr_data + hdr_len;
  const char *eol = (const char *)memchr(val, '\r', (size_t)(end - val));
  if (!eol) eol = (const char *)memchr(val, '\n', (size_t)(end - val));
  if (!eol) eol = end;
  while (val < eol && (*val == ' ' || *val == '\t')) val++;
  while (eol > val && (eol[-1] == ' ' || eol[-1] == '\t')) eol--;
  size_t len = (size_t)(eol - val);
  if (len > 0u && len < out_sz) {
    memcpy(out, val, len);
    out[len] = '\0';
  }
}

static int parse_content_length_header(const char *hdr_data, size_t hdr_len, int *out_has_cl, uint64_t *out_cl) {
  *out_has_cl = 0;
  *out_cl = 0u;
  char val[64];
  extract_header_value(hdr_data, hdr_len, "\r\ncontent-length:", val, sizeof val);
  if (!val[0]) return 1;
  uint64_t v = 0u;
  size_t i = 0u;
  while (val[i]) {
    if (!isdigit((unsigned char)val[i])) return 0;
    uint64_t d = (uint64_t)(val[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
    i++;
  }
  if (i == 0u) return 0;
  *out_has_cl = 1;
  *out_cl = v;
  return 1;
}

static int status_forbids_body(int status) {
  return (status >= 100 && status < 200) || status == 204 || status == 304;
}

static int eq_nocase_prefix_n(const char *s, size_t slen, const char *p) {
  size_t plen = strlen(p);
  if (slen < plen) return 0;
  for (size_t i = 0u; i < plen; i++) {
    if (tolower((unsigned char)s[i]) != tolower((unsigned char)p[i])) return 0;
  }
  return 1;
}

static int is_captive_portal_html(const char *content_type, const char *body, size_t body_len) {
  if (content_type && content_type[0]) {
    size_t ct_len = strlen(content_type);
    if (find_nocase_substr(content_type, ct_len, "text/html") != NULL ||
        find_nocase_substr(content_type, ct_len, "application/xhtml") != NULL) {
      return 1;
    }
  }
  if (!body || body_len == 0u) return 0;
  size_t i = 0u;
  if (body_len >= 3u && (unsigned char)body[0] == 0xEFu && (unsigned char)body[1] == 0xBBu && (unsigned char)body[2] == 0xBFu) {
    i = 3u;
  }
  while (i < body_len && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) i++;
  if (i >= body_len || body[i] != '<') return 0;
  const char *p = body + i;
  size_t rem = body_len - i;
  return eq_nocase_prefix_n(p, rem, "<!doctype") ||
         eq_nocase_prefix_n(p, rem, "<html") ||
         eq_nocase_prefix_n(p, rem, "<head") ||
         eq_nocase_prefix_n(p, rem, "<body") ||
         eq_nocase_prefix_n(p, rem, "<title") ||
         eq_nocase_prefix_n(p, rem, "<meta") ||
         eq_nocase_prefix_n(p, rem, "<script") ||
         eq_nocase_prefix_n(p, rem, "<!--");
}

static int run_http1_exchange(
  void *io_ctx,
  http_write_fn wfn,
  http_read_fn rfn,
  const dp_http_req *req,
  const char *path_query,
  const char *host,
  int port,
  int is_https,
  size_t max_resp,
  dp_http_res *res,
  char *out_loc,
  size_t loc_sz,
  char *out_ct,
  size_t ct_sz,
  char *err,
  size_t err_size
) {
  if (out_loc && loc_sz > 0u) out_loc[0] = '\0';
  if (out_ct && ct_sz > 0u) out_ct[0] = '\0';
  if (err && err_size > 0u) err[0] = '\0';
  dyn_buf wire = { NULL, 0u, 0u };
  char *hdr = (char *)malloc(4800u);
  if (!hdr) goto oom;
  char host_hdr[224];
  if ((is_https && port == 443) || (!is_https && port == 80)) {
    snprintf(host_hdr, sizeof host_hdr, "%s", host);
  } else {
    snprintf(host_hdr, sizeof host_hdr, "%s:%d", host, port);
  }

  const char *accept_hdr = (req->accept && req->accept[0]) ? req->accept : "application/json";
  int hlen = snprintf(
    hdr, 4800u,
    "%s %s HTTP/1.1\r\n"
    "Host: %s\r\n"
    "User-Agent: DreamportsLauncher/1\r\n"
    "Accept: %s\r\n"
    "Accept-Encoding: identity\r\n"
    "Connection: close\r\n",
    req->method, path_query, host_hdr, accept_hdr
  );
  if (hlen <= 0 || (size_t)hlen >= 4800u) {
    free(hdr);
    set_err(err, err_size, "Request header overflow.");
    return 0;
  }
  if (!buf_append(&wire, hdr, (size_t)hlen, 65536u)) {
    free(hdr);
    goto oom;
  }

  if (req->bearer_token && req->bearer_token[0]) {
    int alen = snprintf(hdr, 4800u, "Authorization: Bearer %s\r\n", req->bearer_token);
    if (alen <= 0 || (size_t)alen >= 4800u || !buf_append(&wire, hdr, (size_t)alen, 65536u)) {
      free(hdr);
      goto oom;
    }
  }
  if (strcmp(req->method, "POST") == 0) {
    int blen = snprintf(
      hdr, 4800u,
      "Content-Type: application/json\r\nContent-Length: %llu\r\n",
      (unsigned long long)req->body_len
    );
    if (blen <= 0 || (size_t)blen >= 4800u || !buf_append(&wire, hdr, (size_t)blen, 65536u)) {
      free(hdr);
      goto oom;
    }
  }
  free(hdr);
  if (!buf_append(&wire, "\r\n", 2u, 65536u)) goto oom;

  for (size_t sent = 0u; sent < wire.len;) {
    int n = wfn(io_ctx, wire.data + sent, wire.len - sent, err, err_size);
    if (n < 0) {
      free(wire.data);
      if (!err || !err[0]) set_err(err, err_size, "Failed sending HTTP request.");
      return 0;
    }
    sent += (size_t)n;
  }
  free(wire.data);
  wire.data = NULL;
  wire.len = wire.cap = 0u;

  if (strcmp(req->method, "POST") == 0 && req->json_body && req->body_len > 0u) {
    for (size_t sent = 0u; sent < req->body_len;) {
      int n = wfn(io_ctx, req->json_body + sent, req->body_len - sent, err, err_size);
      if (n < 0) {
        if (!err || !err[0]) set_err(err, err_size, "Failed sending HTTP request body.");
        return 0;
      }
      sent += (size_t)n;
    }
  }

  dyn_buf raw = { NULL, 0u, 0u };
  char *chunk = (char *)malloc(16384u);
  if (!chunk) goto oom;
  int hdr_done = 0;
  size_t hdr_len = 0u;
  int parsed_status = 0;
  int is_chunked = 0;
  int has_cl = 0;
  uint64_t declared_cl = 0u;

  for (;;) {
    int n = rfn(io_ctx, chunk, 16384u, err, err_size);
    if (n < 0) {
      free(chunk);
      free(raw.data);
      if (!err || !err[0]) set_err(err, err_size, "Network read failed or timed out.");
      return 0;
    }
    if (n == 0) break;
    if (!buf_append(&raw, chunk, (size_t)n, max_resp + 65536u)) {
      free(chunk);
      free(raw.data);
      set_err(err, err_size, "Server response exceeded maximum size.");
      return 0;
    }
    if (!hdr_done) {
      size_t lim = raw.len < 65536u ? raw.len : 65536u;
      for (size_t i = 0u; i + 3u < lim; i++) {
        if (raw.data[i] == '\r' && raw.data[i + 1u] == '\n' &&
            raw.data[i + 2u] == '\r' && raw.data[i + 3u] == '\n') {
          hdr_done = 1;
          hdr_len = i;
          break;
        }
      }
      if (!hdr_done && raw.len >= 65536u) {
        free(chunk);
        free(raw.data);
        set_err(err, err_size, "Malformed HTTP response headers.");
        return 0;
      }
      if (hdr_done) {
        if (hdr_len < 12u || strncmp(raw.data, "HTTP/1.", 7) != 0) {
          free(chunk);
          free(raw.data);
          set_err(err, err_size, "Unexpected HTTP protocol version.");
          return 0;
        }
        const char *sp = (const char *)memchr(raw.data, ' ', hdr_len);
        if (!sp || !isdigit((unsigned char)sp[1])) {
          free(chunk);
          free(raw.data);
          set_err(err, err_size, "Missing HTTP status code.");
          return 0;
        }
        parsed_status = atoi(sp + 1);
        const char *te = find_nocase_substr(raw.data, hdr_len, "\r\ntransfer-encoding:");
        if (te) {
          const char *end_hdr = raw.data + hdr_len;
          const char *eol = (const char *)memchr(te + 2u, '\n', (size_t)(end_hdr - (te + 2u)));
          if (!eol) eol = end_hdr;
          if (find_nocase_substr(te, (size_t)(eol - te), "chunked")) is_chunked = 1;
        }
        if (!is_chunked) {
          if (!parse_content_length_header(raw.data, hdr_len, &has_cl, &declared_cl)) {
            free(chunk);
            free(raw.data);
            set_err(err, err_size, "Malformed HTTP Content-Length header.");
            return 0;
          }
          if (has_cl && !status_forbids_body(parsed_status) && declared_cl > (uint64_t)max_resp) {
            free(chunk);
            free(raw.data);
            set_err(err, err_size, "Server response exceeded maximum size.");
            return 0;
          }
        }
      }
    }
    if (hdr_done) {
      size_t body_so_far = raw.len - (hdr_len + 4u);
      if (req->on_progress && !is_redirect_status(parsed_status)) {
        uint64_t shown = (uint64_t)body_so_far;
        uint64_t total = (has_cl && !is_chunked) ? declared_cl : 0u;
        if (total > 0u && shown > total) shown = total;
        req->on_progress(shown, total, req->progress_userdata);
      }
      if (has_cl && !is_chunked && !status_forbids_body(parsed_status) && (uint64_t)body_so_far >= declared_cl) {
        break;
      }
    }
  }
  free(chunk);

  if (!raw.data || !hdr_done) {
    free(raw.data);
    set_err(err, err_size, raw.len < 12u ? "Empty or truncated HTTP response." : "Malformed HTTP response headers.");
    return 0;
  }

  res->status_code = parsed_status;
  extract_header_value(raw.data, hdr_len, "\r\nlocation:", out_loc, loc_sz);
  extract_header_value(raw.data, hdr_len, "\r\ncontent-type:", out_ct, ct_sz);

  const char *body_src = raw.data + hdr_len + 4u;
  size_t body_raw_len = raw.len - hdr_len - 4u;

  dyn_buf body_out = { NULL, 0u, 0u };
  if (is_chunked) {
    if (!decode_chunked_body(body_src, body_raw_len, max_resp, &body_out)) {
      free(body_out.data);
      free(raw.data);
      set_err(err, err_size, "Invalid chunked HTTP body.");
      return 0;
    }
  } else {
    size_t take = body_raw_len;
    if (has_cl && !status_forbids_body(res->status_code)) {
      if (declared_cl > (uint64_t)max_resp) {
        free(body_out.data);
        free(raw.data);
        set_err(err, err_size, "Server response exceeded maximum size.");
        return 0;
      }
      if ((uint64_t)body_raw_len < declared_cl) {
        free(body_out.data);
        free(raw.data);
        set_err(err, err_size, "Server response was truncated before reaching Content-Length.");
        return 0;
      }
      take = (size_t)declared_cl;
    }
    if (take > max_resp || !buf_append(&body_out, body_src, take, max_resp)) {
      free(body_out.data);
      free(raw.data);
      set_err(err, err_size, "Server response exceeded maximum size.");
      return 0;
    }
  }

  free(raw.data);
  if (!body_out.data) {
    body_out.data = (char *)calloc(1u, 1u);
    if (!body_out.data) return 0;
  }
  res->body = body_out.data;
  res->body_len = body_out.len;
  return 1;

oom:
  free(wire.data);
  set_err(err, err_size, "Out of memory during HTTP exchange.");
  return 0;
}

#if defined(__linux__) && !defined(__ANDROID__)
static pthread_mutex_t g_ssl_ctx_mu = PTHREAD_MUTEX_INITIALIZER;
static SSL_CTX *g_ssl_ctx = NULL;

static SSL_CTX *get_shared_ssl_ctx(char *err, size_t err_size) {
  pthread_mutex_lock(&g_ssl_ctx_mu);
  if (!g_ssl_ctx) {
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    if (!ctx) {
      pthread_mutex_unlock(&g_ssl_ctx_mu);
      set_err(err, err_size, "Failed initializing TLS context.");
      return NULL;
    }
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    if (!SSL_CTX_set_default_verify_paths(ctx)) {
      SSL_CTX_free(ctx);
      pthread_mutex_unlock(&g_ssl_ctx_mu);
      set_err(err, err_size, "Failed loading system CA certificates.");
      return NULL;
    }
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
    g_ssl_ctx = ctx;
  }
  SSL_CTX *ret = g_ssl_ctx;
  pthread_mutex_unlock(&g_ssl_ctx_mu);
  return ret;
}

static int http_io_write_ssl(void *vctx, const char *buf, size_t len, char *err, size_t err_size) {
  http_io_ctx *ctx = (http_io_ctx *)vctx;
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return -1;
    }
    int n = SSL_write(ctx->ssl, buf, (int)len);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return n;
    }
    int se = SSL_get_error(ctx->ssl, n);
    if (se == SSL_ERROR_WANT_READ) {
      if (!wait_sock_ready(ctx->sock, 0, ctx, err, err_size)) return -1;
      continue;
    }
    if (se == SSL_ERROR_WANT_WRITE) {
      if (!wait_sock_ready(ctx->sock, 1, ctx, err, err_size)) return -1;
      continue;
    }
    if (se == SSL_ERROR_SYSCALL && errno == EINTR) continue;
    return -1;
  }
}

static int http_io_read_ssl(void *vctx, char *buf, size_t cap, char *err, size_t err_size) {
  http_io_ctx *ctx = (http_io_ctx *)vctx;
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return -1;
    }
    int n = SSL_read(ctx->ssl, buf, (int)cap);
    if (n > 0) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return n;
    }
    int se = SSL_get_error(ctx->ssl, n);
    if (se == SSL_ERROR_ZERO_RETURN) return 0;
    if (se == SSL_ERROR_WANT_READ) {
      if (!wait_sock_ready(ctx->sock, 0, ctx, err, err_size)) return -1;
      continue;
    }
    if (se == SSL_ERROR_WANT_WRITE) {
      if (!wait_sock_ready(ctx->sock, 1, ctx, err, err_size)) return -1;
      continue;
    }
    if (se == SSL_ERROR_SYSCALL && errno == EINTR) continue;
    return -1;
  }
}

static int ssl_connect_with_deadline(SSL *ssl, http_io_ctx *ctx, char *err, size_t err_size) {
  for (;;) {
    if (req_canceled(ctx->req)) {
      set_err(err, err_size, "Request cancelled.");
      return 0;
    }
    int rc = SSL_connect(ssl);
    if (rc == 1) {
      ctx->last_activity_ms = dp_net_clock_ms();
      return 1;
    }
    int se = SSL_get_error(ssl, rc);
    if (se == SSL_ERROR_WANT_READ) {
      if (!wait_sock_ready(ctx->sock, 0, ctx, err, err_size)) return 0;
      continue;
    }
    if (se == SSL_ERROR_WANT_WRITE) {
      if (!wait_sock_ready(ctx->sock, 1, ctx, err, err_size)) return 0;
      continue;
    }
    if (se == SSL_ERROR_SYSCALL && errno == EINTR) continue;
    set_err(err, err_size, "TLS certificate verification or handshake failed.");
    return 0;
  }
}

static int https_request_openssl(
  const dp_http_req *req,
  const http_io_ctx *deadline_base,
  const char *path_query,
  const char *host,
  int port,
  size_t max_resp,
  dp_http_res *res,
  char *out_loc,
  size_t loc_sz,
  char *out_ct,
  size_t ct_sz,
  char *err,
  size_t err_size
) {
  dp_sock_t sock = tcp_connect_host(host, port, deadline_base, err, err_size);
  if (sock == DP_INVALID_SOCK) return 0;

  SSL_CTX *ctx = get_shared_ssl_ctx(err, err_size);
  if (!ctx) {
    sock_close(sock);
    return 0;
  }

  SSL *ssl = SSL_new(ctx);
  if (!ssl) {
    sock_close(sock);
    set_err(err, err_size, "Failed creating TLS session.");
    return 0;
  }
  SSL_set_fd(ssl, sock);

  struct in_addr ip4;
  int is_ip = inet_pton(AF_INET, host, &ip4) == 1;
  if (is_ip) {
    X509_VERIFY_PARAM *vparam = SSL_get0_param(ssl);
    if (!vparam || X509_VERIFY_PARAM_set1_ip_asc(vparam, host) != 1) {
      SSL_free(ssl);
      sock_close(sock);
      set_err(err, err_size, "TLS IP verification setup failed.");
      return 0;
    }
  } else {
    SSL_set_tlsext_host_name(ssl, host);
    SSL_set1_host(ssl, host);
  }

  http_io_ctx io = *deadline_base;
  io.sock = sock;
  io.ssl = ssl;
  io.last_activity_ms = dp_net_clock_ms();

  if (!ssl_connect_with_deadline(ssl, &io, err, err_size)) {
    SSL_free(ssl);
    sock_close(sock);
    return 0;
  }

  int ok = run_http1_exchange(&io, http_io_write_ssl, http_io_read_ssl, req, path_query, host, port, 1,
                              max_resp, res, out_loc, loc_sz, out_ct, ct_sz, err, err_size);
  (void)SSL_shutdown(ssl);
  SSL_free(ssl);
  sock_close(sock);
  return ok;
}
#endif

#if defined(_WIN32)
static wchar_t *utf8_to_wide(const char *s) {
  if (!s) return NULL;
  int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  if (need <= 0) return NULL;
  wchar_t *w = (wchar_t *)calloc((size_t)need, sizeof(wchar_t));
  if (!w) return NULL;
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, need);
  return w;
}

static int https_request_winhttp(
  const dp_http_req *req,
  const char *path_query,
  const char *host,
  int port,
  size_t max_resp,
  dp_http_res *res,
  char *out_loc,
  size_t loc_sz,
  char *out_ct,
  size_t ct_sz,
  char *err,
  size_t err_size
) {
  if (out_loc && loc_sz > 0u) out_loc[0] = '\0';
  if (out_ct && ct_sz > 0u) out_ct[0] = '\0';
  if (req_canceled(req)) {
    set_err(err, err_size, "Request cancelled.");
    return 0;
  }
  int io_ms = (req->idle_timeout_ms > 0) ? req->idle_timeout_ms : (req->timeout_ms > 0 ? req->timeout_ms : DP_NET_DEFAULT_TIMEOUT_MS);
  int conn_ms = req->timeout_ms > 0 ? (req->timeout_ms < 30000 ? req->timeout_ms : 30000) : DP_NET_DEFAULT_TIMEOUT_MS;
  wchar_t *w_host = utf8_to_wide(host);
  wchar_t *w_method = utf8_to_wide(req->method);
  wchar_t *w_path = utf8_to_wide(path_query);
  if (!w_host || !w_method || !w_path) {
    free(w_host);
    free(w_method);
    free(w_path);
    set_err(err, err_size, "Out of memory preparing HTTPS request.");
    return 0;
  }

  int ok = 0;
  HINTERNET sess = WinHttpOpen(L"DreamportsLauncher/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sess) {
    sess = WinHttpOpen(L"DreamportsLauncher/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  }
  HINTERNET conn = NULL;
  HINTERNET hreq = NULL;
  if (!sess) {
    set_err(err, err_size, "WinHTTP session failed.");
    goto cleanup;
  }
  {
    DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    if (!WinHttpSetOption(sess, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos)) {
      protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
      (void)WinHttpSetOption(sess, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos);
    }
  }
  WinHttpSetTimeouts(sess, conn_ms, conn_ms, io_ms, io_ms);
  conn = WinHttpConnect(sess, w_host, (INTERNET_PORT)port, 0);
  if (!conn) {
    set_err(err, err_size, "Could not connect to server.");
    goto cleanup;
  }
  hreq = WinHttpOpenRequest(conn, w_method, w_path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  if (!hreq) {
    set_err(err, err_size, "Could not open HTTPS request.");
    goto cleanup;
  }

  DWORD dis = WINHTTP_DISABLE_REDIRECTS;
  WinHttpSetOption(hreq, WINHTTP_OPTION_DISABLE_FEATURE, &dis, sizeof dis);

  {
    const char *acc = (req->accept && req->accept[0]) ? req->accept : "application/json";
    char acc_line[160];
    snprintf(acc_line, sizeof acc_line, "Accept: %s\r\n", acc);
    wchar_t *w_acc = utf8_to_wide(acc_line);
    if (w_acc) {
      WinHttpAddRequestHeaders(hreq, w_acc, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
      free(w_acc);
    }
  }
  if (req->bearer_token && req->bearer_token[0]) {
    char auth_line[300];
    snprintf(auth_line, sizeof auth_line, "Authorization: Bearer %s\r\n", req->bearer_token);
    wchar_t *w_auth = utf8_to_wide(auth_line);
    if (w_auth) {
      WinHttpAddRequestHeaders(hreq, w_auth, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
      free(w_auth);
    }
  }
  if (strcmp(req->method, "POST") == 0) {
    WinHttpAddRequestHeaders(hreq, L"Content-Type: application/json\r\n", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
  }

  const void *body_ptr = (req->json_body && req->body_len > 0u) ? req->json_body : WINHTTP_NO_REQUEST_DATA;
  DWORD body_sz = (req->json_body && req->body_len > 0u) ? (DWORD)req->body_len : 0u;
  if (!WinHttpSendRequest(hreq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, (LPVOID)body_ptr, body_sz, body_sz, 0) ||
      !WinHttpReceiveResponse(hreq, NULL)) {
    set_err(err, err_size, "HTTPS request failed or TLS verification rejected the server.");
    goto cleanup;
  }

  DWORD status = 0;
  DWORD status_sz = sizeof status;
  if (!WinHttpQueryHeaders(hreq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX)) {
    set_err(err, err_size, "Missing HTTP status code.");
    goto cleanup;
  }
  res->status_code = (int)status;

  if (out_loc && loc_sz > 0u) {
    DWORD wbytes = 4096u * (DWORD)sizeof(wchar_t);
    wchar_t *wloc = (wchar_t *)calloc(4096u, sizeof(wchar_t));
    if (wloc) {
      if (WinHttpQueryHeaders(hreq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                              wloc, &wbytes, WINHTTP_NO_HEADER_INDEX)) {
        (void)WideCharToMultiByte(CP_UTF8, 0, wloc, -1, out_loc, (int)loc_sz, NULL, NULL);
      }
      free(wloc);
    }
  }
  if (out_ct && ct_sz > 0u) {
    wchar_t wct[128];
    DWORD wct_bytes = (DWORD)sizeof wct;
    if (WinHttpQueryHeaders(hreq, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX,
                            wct, &wct_bytes, WINHTTP_NO_HEADER_INDEX)) {
      (void)WideCharToMultiByte(CP_UTF8, 0, wct, -1, out_ct, (int)ct_sz, NULL, NULL);
    }
  }

  int has_cl = 0;
  uint64_t declared_cl = 0u;
  {
    wchar_t wcl[32];
    DWORD wcl_bytes = (DWORD)sizeof wcl;
    if (WinHttpQueryHeaders(hreq, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            wcl, &wcl_bytes, WINHTTP_NO_HEADER_INDEX)) {
      char cl_str[32];
      if (WideCharToMultiByte(CP_UTF8, 0, wcl, -1, cl_str, (int)sizeof cl_str, NULL, NULL) > 0 && isdigit((unsigned char)cl_str[0])) {
        declared_cl = (uint64_t)strtoull(cl_str, NULL, 10);
        has_cl = 1;
        if (!status_forbids_body(res->status_code) && declared_cl > (uint64_t)max_resp) {
          set_err(err, err_size, "Server response exceeded maximum size.");
          goto cleanup;
        }
      }
    }
  }

  dyn_buf out = { NULL, 0u, 0u };
  char *chunk = (char *)malloc(16384u);
  if (!chunk) goto cleanup;
  for (;;) {
    if (req_canceled(req)) {
      free(chunk);
      free(out.data);
      set_err(err, err_size, "Request cancelled.");
      goto cleanup;
    }
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(hreq, &avail)) {
      free(chunk);
      free(out.data);
      set_err(err, err_size, "Failed reading HTTPS response.");
      goto cleanup;
    }
    if (avail == 0) break;
    while (avail > 0) {
      if (req_canceled(req)) {
        free(chunk);
        free(out.data);
        set_err(err, err_size, "Request cancelled.");
        goto cleanup;
      }
      DWORD want = avail > 16384u ? 16384u : avail;
      DWORD got = 0;
      if (!WinHttpReadData(hreq, chunk, want, &got)) {
        free(chunk);
        free(out.data);
        set_err(err, err_size, "Failed reading HTTPS body.");
        goto cleanup;
      }
      if (got == 0) break;
      if (!buf_append(&out, chunk, got, max_resp)) {
        free(chunk);
        free(out.data);
        set_err(err, err_size, "Server response exceeded maximum size.");
        goto cleanup;
      }
      if (req->on_progress && !is_redirect_status(res->status_code)) {
        req->on_progress((uint64_t)out.len, has_cl ? declared_cl : 0u, req->progress_userdata);
      }
      avail -= got;
    }
  }
  free(chunk);
  if (has_cl && !status_forbids_body(res->status_code) && (uint64_t)out.len < declared_cl) {
    free(out.data);
    set_err(err, err_size, "Server response was truncated before reaching Content-Length.");
    goto cleanup;
  }
  if (!out.data) out.data = (char *)calloc(1u, 1u);
  if (!out.data) goto cleanup;
  res->body = out.data;
  res->body_len = out.len;
  ok = 1;

cleanup:
  if (hreq) WinHttpCloseHandle(hreq);
  if (conn) WinHttpCloseHandle(conn);
  if (sess) WinHttpCloseHandle(sess);
  free(w_host);
  free(w_method);
  free(w_path);
  return ok;
}
#endif

#if defined(__APPLE__)
typedef struct curl_write_ctx {
  dyn_buf buf;
  size_t max_bytes;
  const dp_http_req *req;
} curl_write_ctx;

typedef struct curl_loc_ctx {
  char *out;
  size_t cap;
  char *ct;
  size_t ct_cap;
} curl_loc_ctx;

static size_t curl_write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
  curl_write_ctx *ctx = (curl_write_ctx *)userdata;
  if (req_canceled(ctx->req)) return 0u;
  if (size == 0u || nmemb == 0u) return 0u;
  if (nmemb > ctx->max_bytes / size) return 0u;
  size_t total = size * nmemb;
  if (!buf_append(&ctx->buf, ptr, total, ctx->max_bytes)) return 0u;
  return total;
}

static int curl_xferinfo_cb(void *userdata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
  (void)ultotal;
  (void)ulnow;
  const dp_http_req *req = (const dp_http_req *)userdata;
  if (req_canceled(req)) return 1;
  if (req && req->on_progress && dlnow >= 0) {
    req->on_progress((uint64_t)dlnow, dltotal > 0 ? (uint64_t)dltotal : 0u, req->progress_userdata);
  }
  return 0;
}

static size_t curl_header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
  curl_loc_ctx *lctx = (curl_loc_ctx *)userdata;
  size_t total = size * nitems;
  if (lctx && lctx->out && lctx->cap > 0u && total > 9u &&
      find_nocase_substr(buffer, total, "location:") == buffer) {
    const char *v = buffer + 9;
    const char *e = buffer + total;
    while (v < e && (*v == ' ' || *v == '\t')) v++;
    while (e > v && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' ' || e[-1] == '\t')) e--;
    size_t n = (size_t)(e - v);
    if (n > 0u && n < lctx->cap) {
      memcpy(lctx->out, v, n);
      lctx->out[n] = '\0';
    }
  } else if (lctx && lctx->ct && lctx->ct_cap > 0u && total > 13u &&
             find_nocase_substr(buffer, total, "content-type:") == buffer) {
    const char *v = buffer + 13;
    const char *e = buffer + total;
    while (v < e && (*v == ' ' || *v == '\t')) v++;
    while (e > v && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' ' || e[-1] == '\t')) e--;
    size_t n = (size_t)(e - v);
    if (n > 0u && n < lctx->ct_cap) {
      memcpy(lctx->ct, v, n);
      lctx->ct[n] = '\0';
    }
  }
  return total;
}

static void start_curl(void) {
  (void)curl_global_init(CURL_GLOBAL_DEFAULT);
}

static int https_request_curl(
  const dp_http_req *req,
  const char *norm_origin,
  const char *path_query,
  size_t max_resp,
  dp_http_res *res,
  char *out_loc,
  size_t loc_sz,
  char *out_ct,
  size_t ct_sz,
  char *err,
  size_t err_size
) {
  if (out_loc && loc_sz > 0u) out_loc[0] = '\0';
  if (out_ct && ct_sz > 0u) out_ct[0] = '\0';
  if (req_canceled(req)) {
    set_err(err, err_size, "Request cancelled.");
    return 0;
  }
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  (void)pthread_once(&once, start_curl);

  char *full_url = (char *)malloc(4608u);
  if (!full_url) {
    set_err(err, err_size, "Out of memory building URL.");
    return 0;
  }
  if (snprintf(full_url, 4608u, "%s%s", norm_origin, path_query) >= 4608) {
    free(full_url);
    set_err(err, err_size, "Request URL too long.");
    return 0;
  }

  CURL *curl = curl_easy_init();
  if (!curl) {
    free(full_url);
    set_err(err, err_size, "Failed initializing libcurl.");
    return 0;
  }

  curl_write_ctx wctx = { { NULL, 0u, 0u }, max_resp, req };
  curl_loc_ctx lctx = { out_loc, loc_sz, out_ct, ct_sz };
  struct curl_slist *headers = NULL;
  headers = curl_slist_append(headers, "User-Agent: DreamportsLauncher/1");
  {
    const char *acc = (req->accept && req->accept[0]) ? req->accept : "application/json";
    char acc_hdr[160];
    snprintf(acc_hdr, sizeof acc_hdr, "Accept: %s", acc);
    headers = curl_slist_append(headers, acc_hdr);
  }
  if (req->bearer_token && req->bearer_token[0]) {
    char auth_hdr[300];
    snprintf(auth_hdr, sizeof auth_hdr, "Authorization: Bearer %s", req->bearer_token);
    headers = curl_slist_append(headers, auth_hdr);
  }
  if (strcmp(req->method, "POST") == 0) {
    headers = curl_slist_append(headers, "Content-Type: application/json");
  }

  long ms = req->timeout_ms > 0 ? (long)req->timeout_ms : (long)DP_NET_DEFAULT_TIMEOUT_MS;
  long conn_ms = ms < 30000L ? ms : 30000L;
  curl_easy_setopt(curl, CURLOPT_URL, full_url);
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 0L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
  curl_easy_setopt(curl, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
  /* CURLOPT_PROTOCOLS_STR is a value of curl's enum, not a macro, so the version says whether it's there: 7.85.0 added
     it and deprecated CURLOPT_PROTOCOLS */
#if LIBCURL_VERSION_NUM >= 0x075500
  curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
  curl_easy_setopt(curl, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
#endif
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, conn_ms);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, ms);
  if (req->idle_timeout_ms > 0) {
    long idle_s = (long)((req->idle_timeout_ms + 999) / 1000);
    if (idle_s < 1L) idle_s = 1L;
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, idle_s);
  }
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &wctx);
  curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, curl_header_cb);
  curl_easy_setopt(curl, CURLOPT_HEADERDATA, &lctx);
  if (req->cancel_flag || req->on_progress) {
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_xferinfo_cb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)req);
  }

  if (strcmp(req->method, "POST") == 0) {
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, req->json_body ? req->json_body : "");
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)req->body_len);
  } else {
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
  }

  CURLcode cc = curl_easy_perform(curl);
  long code = 0;
  if (cc == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  free(full_url);

  if (cc != CURLE_OK) {
    free(wctx.buf.data);
    set_err(err, err_size, req_canceled(req) ? "Request cancelled." : curl_easy_strerror(cc));
    return 0;
  }
  if (!wctx.buf.data) {
    wctx.buf.data = (char *)calloc(1u, 1u);
    if (!wctx.buf.data) return 0;
  }
  res->status_code = (int)code;
  res->body = wctx.buf.data;
  res->body_len = wctx.buf.len;
  return 1;
}
#endif

static int eq_nocase_prefix(const char *s, const char *p) {
  while (*p) {
    if (tolower((unsigned char)*s) != tolower((unsigned char)*p)) return 0;
    s++;
    p++;
  }
  return 1;
}

int dp_net_resolve_redirect(
  const char *prev_origin,
  const char *prev_path,
  const char *location,
  char *out_origin,
  size_t origin_sz,
  char *out_path,
  size_t path_sz,
  char *err,
  size_t err_size
) {
  if (!prev_origin || !location || !location[0] || !out_origin || !out_path || origin_sz < 16u || path_sz < 4u) {
    set_err(err, err_size, "Empty or missing redirect location.");
    return 0;
  }
  int prev_https = eq_nocase_prefix(prev_origin, "https://");

  size_t loc_len = strlen(location);
  const char *hash = (const char *)memchr(location, '#', loc_len);
  if (hash) loc_len = (size_t)(hash - location);
  while (loc_len > 0u && (location[loc_len - 1u] == ' ' || location[loc_len - 1u] == '\t')) loc_len--;
  if (loc_len == 0u || loc_len >= path_sz) {
    set_err(err, err_size, "Redirect location is empty or too long.");
    return 0;
  }
  for (size_t i = 0u; i < loc_len; i++) {
    unsigned char ch = (unsigned char)location[i];
    if (ch <= 0x20u || ch == 0x7Fu) {
      set_err(err, err_size, "Invalid control character in redirect location.");
      return 0;
    }
  }

  const char *scheme_sep = strstr(location, "://");
  if (scheme_sep && (size_t)(scheme_sep - location) < loc_len) {
    int loc_https = eq_nocase_prefix(location, "https://");
    int loc_http = eq_nocase_prefix(location, "http://");
    if (!loc_https && !loc_http) {
      set_err(err, err_size, "Refused non-HTTP redirect scheme.");
      return 0;
    }
    if (prev_https && !loc_https) {
      set_err(err, err_size, "Refused unsafe HTTPS-to-HTTP redirect downgrade.");
      return 0;
    }
    const char *auth = location + (loc_https ? 8u : 7u);
    size_t rem = (location + loc_len) - auth;
    const char *slash = (const char *)memchr(auth, '/', rem);
    const char *qmark = (const char *)memchr(auth, '?', rem);
    const char *end_auth = (!slash || (qmark && qmark < slash)) ? qmark : slash;
    size_t alen = end_auth ? (size_t)(end_auth - auth) : rem;
    if (alen == 0u || alen >= 240u) {
      set_err(err, err_size, "Invalid authority in redirect location.");
      return 0;
    }
    char raw_orig[260];
    snprintf(raw_orig, sizeof raw_orig, "%s://%.*s", loc_https ? "https" : "http", (int)alen, auth);
    if (!dp_profile_normalize_server_url(raw_orig, out_origin, origin_sz)) {
      set_err(err, err_size, "Refused insecure or invalid redirect target.");
      return 0;
    }
    if (!end_auth) {
      snprintf(out_path, path_sz, "/");
    } else if (*end_auth == '?') {
      snprintf(out_path, path_sz, "/%.*s", (int)(rem - alen), end_auth);
    } else {
      snprintf(out_path, path_sz, "%.*s", (int)(rem - alen), end_auth);
    }
  } else if (loc_len >= 2u && location[0] == '/' && location[1] == '/') {
    const char *auth = location + 2u;
    size_t rem = loc_len - 2u;
    const char *slash = (const char *)memchr(auth, '/', rem);
    size_t alen = slash ? (size_t)(slash - auth) : rem;
    if (alen == 0u || alen >= 240u) {
      set_err(err, err_size, "Invalid authority in protocol-relative redirect.");
      return 0;
    }
    char raw_orig[260];
    snprintf(raw_orig, sizeof raw_orig, "%s://%.*s", prev_https ? "https" : "http", (int)alen, auth);
    if (!dp_profile_normalize_server_url(raw_orig, out_origin, origin_sz)) {
      set_err(err, err_size, "Refused insecure or invalid redirect target.");
      return 0;
    }
    if (!slash) snprintf(out_path, path_sz, "/");
    else snprintf(out_path, path_sz, "%.*s", (int)(rem - alen), slash);
  } else if (location[0] == '/') {
    snprintf(out_origin, origin_sz, "%s", prev_origin);
    snprintf(out_path, path_sz, "%.*s", (int)loc_len, location);
  } else {
    snprintf(out_origin, origin_sz, "%s", prev_origin);
    const char *base = (prev_path && prev_path[0] == '/') ? prev_path : "/";
    if (location[0] == '?') {
      const char *q = strchr(base, '?');
      size_t blen = q ? (size_t)(q - base) : strlen(base);
      snprintf(out_path, path_sz, "%.*s%.*s", (int)blen, base, (int)loc_len, location);
    } else {
      const char *q = strchr(base, '?');
      size_t blen = q ? (size_t)(q - base) : strlen(base);
      const char *last_sl = NULL;
      for (size_t i = 0u; i < blen; i++) {
        if (base[i] == '/') last_sl = base + i;
      }
      size_t dlen = last_sl ? (size_t)(last_sl - base + 1) : 1u;
      snprintf(out_path, path_sz, "%.*s%.*s", (int)dlen, base, (int)loc_len, location);
    }
  }

  if (!valid_path_query(out_path)) {
    set_err(err, err_size, "Invalid redirect path.");
    return 0;
  }
  return 1;
}

static int is_redirect_status(int status) {
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

int dp_http_request(const dp_http_req *req, dp_http_res *res, char *err, size_t err_size) {
  /* callers pass stack buffers; the send and read fallbacks test err[0], so it starts empty */
  if (err && err_size) err[0] = '\0';
  if (res) memset(res, 0, sizeof *res);
  if (!req || !res || !req->method || !req->server_url || !req->path_query) {
    set_err(err, err_size, "Invalid HTTP request.");
    return 0;
  }
  if (strcmp(req->method, "GET") != 0 && strcmp(req->method, "POST") != 0) {
    set_err(err, err_size, "Unsupported HTTP method.");
    return 0;
  }
  if (req->max_response_bytes > DP_NET_MAX_DOWNLOAD_BYTES || req->body_len > DP_NET_MAX_RESPONSE_BYTES) {
    set_err(err, err_size, "Configured HTTP size limit too large.");
    return 0;
  }
  size_t max_resp = req->max_response_bytes > 0u ? req->max_response_bytes : DP_NET_MAX_RESPONSE_BYTES;

  char *cur_origin = (char *)malloc(256u);
  char *cur_path = (char *)malloc(4096u);
  char *loc = (char *)malloc(4096u);
  if (!cur_origin || !cur_path || !loc) {
    free(cur_origin);
    free(cur_path);
    free(loc);
    set_err(err, err_size, "Out of memory preparing HTTP request.");
    return 0;
  }

  if (!dp_profile_normalize_server_url(req->server_url, cur_origin, 256u)) {
    free(cur_origin); free(cur_path); free(loc);
    set_err(err, err_size, "Server address must use https:// (or http://127.0.0.1 / localhost).");
    return 0;
  }
  if (!valid_path_query(req->path_query) || !valid_token_header(req->bearer_token)) {
    free(cur_origin); free(cur_path); free(loc);
    set_err(err, err_size, "Malformed request path or credential header.");
    return 0;
  }
  snprintf(cur_path, 4096u, "%s", req->path_query);

  int allow_redir = (strcmp(req->method, "GET") == 0 && (!req->bearer_token || !req->bearer_token[0]) && req->max_redirects > 0);
  int max_hops = allow_redir ? (req->max_redirects > DP_NET_MAX_REDIRECTS ? DP_NET_MAX_REDIRECTS : req->max_redirects) : 0;

  uint64_t now_ms = dp_net_clock_ms();
  uint64_t total_ms = (req->timeout_ms > 0) ? (uint64_t)req->timeout_ms : (uint64_t)DP_NET_DEFAULT_TIMEOUT_MS;
  uint64_t idle_ms = (req->idle_timeout_ms > 0) ? (uint64_t)req->idle_timeout_ms : 0u;
  if (idle_ms > 0u && req->timeout_ms <= 0) total_ms = 600000u;

  http_io_ctx deadline_base;
  memset(&deadline_base, 0, sizeof deadline_base);
  deadline_base.sock = DP_INVALID_SOCK;
  deadline_base.req = req;
  deadline_base.hard_deadline_ms = now_ms + total_ms;
  deadline_base.idle_timeout_ms = idle_ms;
  deadline_base.last_activity_ms = now_ms;

  char content_type[128];
  content_type[0] = '\0';

  int ok = 0;
  for (int hop = 0; ; hop++) {
    if (req_canceled(req)) {
      set_err(err, err_size, "Request cancelled.");
      ok = 0;
      break;
    }
    int is_https = 0;
    char host[200];
    int port = 0;
    if (!split_origin(cur_origin, &is_https, host, sizeof host, &port)) {
      set_err(err, err_size, "Could not parse server origin.");
      ok = 0;
      break;
    }

    loc[0] = '\0';
    content_type[0] = '\0';
    deadline_base.last_activity_ms = dp_net_clock_ms();
    if (!is_https) {
      dp_sock_t sock = tcp_connect_host(host, port, &deadline_base, err, err_size);
      if (sock == DP_INVALID_SOCK) { ok = 0; break; }
      http_io_ctx io = deadline_base;
      io.sock = sock;
      io.last_activity_ms = dp_net_clock_ms();
      ok = run_http1_exchange(&io, http_io_write_plain, http_io_read_plain, req, cur_path, host, port, 0,
                              max_resp, res, loc, 4096u, content_type, sizeof content_type, err, err_size);
      sock_close(sock);
    } else if (g_android_http_fn) {
      size_t full_sz = strlen(cur_origin) + strlen(cur_path) + 4u;
      char *full_url = (char *)malloc(full_sz);
      if (!full_url) {
        set_err(err, err_size, "Out of memory building request URL.");
        ok = 0;
      } else {
        snprintf(full_url, full_sz, "%s%s", cur_origin, cur_path);
        ok = g_android_http_fn(req, full_url, max_resp, res, loc, 4096u, err, err_size);
        free(full_url);
      }
    } else {
#if defined(__ANDROID__)
      set_err(err, err_size, "Android HTTPS bridge is not initialized.");
      ok = 0;
#elif defined(__linux__)
      ok = https_request_openssl(req, &deadline_base, cur_path, host, port, max_resp, res,
                                 loc, 4096u, content_type, sizeof content_type, err, err_size);
#elif defined(_WIN32)
      ok = https_request_winhttp(req, cur_path, host, port, max_resp, res,
                                 loc, 4096u, content_type, sizeof content_type, err, err_size);
#elif defined(__APPLE__)
      ok = https_request_curl(req, cur_origin, cur_path, max_resp, res,
                              loc, 4096u, content_type, sizeof content_type, err, err_size);
#else
      set_err(err, err_size, "HTTPS is not supported on this platform.");
      ok = 0;
#endif
    }
    if (!ok) break;
    if (!is_redirect_status(res->status_code) || max_hops == 0) break;
    if (hop >= max_hops) {
      dp_http_res_free(res);
      set_err(err, err_size, "Too many HTTP redirects.");
      ok = 0;
      break;
    }
    char next_origin[256];
    char *next_path = (char *)malloc(4096u);
    if (!next_path) {
      dp_http_res_free(res);
      set_err(err, err_size, "Out of memory following redirect.");
      ok = 0;
      break;
    }
    int r_ok = dp_net_resolve_redirect(cur_origin, cur_path, loc, next_origin, sizeof next_origin, next_path, 4096u, err, err_size);
    dp_http_res_free(res);
    if (!r_ok) {
      free(next_path);
      ok = 0;
      break;
    }
    snprintf(cur_origin, 256u, "%s", next_origin);
    snprintf(cur_path, 4096u, "%s", next_path);
    free(next_path);
  }

  if (ok) {
    int wants_json = (!req->accept || !req->accept[0] ||
                      find_nocase_substr(req->accept, strlen(req->accept), "application/json") != NULL);
    if (wants_json && res->status_code >= 200 && res->status_code < 300 &&
        is_captive_portal_html(content_type, res->body, res->body_len)) {
      dp_http_res_free(res);
      set_err(err, err_size, "Network returned an HTML page instead of JSON (possible captive portal).");
      ok = 0;
    }
  }

  free(cur_origin);
  free(cur_path);
  free(loc);
  return ok;
}

void dp_http_res_free(dp_http_res *res) {
  if (!res) return;
  free(res->body);
  memset(res, 0, sizeof *res);
}

/* --- Non-Blocking 127.0.0.1 Loopback Server ----------------------------------------------- */

struct dp_loopback_server {
  dp_sock_t sock;
  uint16_t port;
};

static int hex_val(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + c - 'a';
  if (c >= 'A' && c <= 'F') return 10 + c - 'A';
  return -1;
}

static void url_decode_param(const char *src, size_t len, char *out, size_t out_sz) {
  size_t o = 0u;
  for (size_t i = 0u; i < len && o + 1u < out_sz; i++) {
    char c = src[i];
    if (c == '+') {
      out[o++] = ' ';
    } else if (c == '%' && i + 2u < len) {
      int hi = hex_val(src[i + 1u]);
      int lo = hex_val(src[i + 2u]);
      if (hi >= 0 && lo >= 0) {
        out[o++] = (char)((hi << 4) | lo);
        i += 2u;
      } else {
        out[o++] = c;
      }
    } else {
      out[o++] = c;
    }
  }
  out[o] = '\0';
}

static void extract_query_param(
  const char *query,
  const char *name,
  char *out,
  size_t out_sz
) {
  if (!out || !out_sz) return;
  out[0] = '\0';
  if (!query || !name) return;
  size_t nlen = strlen(name);
  const char *p = query;
  while (*p) {
    const char *amp = strchr(p, '&');
    size_t seg = amp ? (size_t)(amp - p) : strlen(p);
    const char *eq = (const char *)memchr(p, '=', seg);
    if (eq && (size_t)(eq - p) == nlen && strncmp(p, name, nlen) == 0) {
      url_decode_param(eq + 1, seg - nlen - 1u, out, out_sz);
      return;
    }
    p = amp ? (amp + 1) : (p + seg);
  }
}

static void send_loopback_reply(dp_sock_t client, int status, const char *title, const char *body_msg) {
  char body[512];
  int blen = snprintf(
    body, sizeof body,
    "<!doctype html><html><head><meta charset=\"utf-8\"><title>%s</title>"
    "<style>body{font-family:system-ui,sans-serif;max-width:34rem;margin:4rem auto;padding:0 1.25rem;color:#1b1e23}"
    "h1{font-size:1.35rem}p{line-height:1.5}</style></head><body><h1>%s</h1><p>%s</p></body></html>",
    title, title, body_msg
  );
  if (blen < 0 || (size_t)blen >= sizeof body) blen = 0;

  char hdr[512];
  int hlen = snprintf(
    hdr, sizeof hdr,
    "HTTP/1.1 %d %s\r\n"
    "Content-Type: text/html; charset=utf-8\r\n"
    "Content-Length: %d\r\n"
    "Cache-Control: no-store\r\n"
    "Referrer-Policy: no-referrer\r\n"
    "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\n"
    "Connection: close\r\n\r\n",
    status, status == 200 ? "OK" : (status == 400 ? "Bad Request" : "Not Found"), blen
  );
  if (hlen > 0) (void)sock_write_cb(&client, hdr, (size_t)hlen);
  if (blen > 0) (void)sock_write_cb(&client, body, (size_t)blen);
}

dp_loopback_server *dp_loopback_start(uint16_t *out_port, char *err, size_t err_size) {
  if (out_port) *out_port = 0;
  if (!ensure_net_init()) {
    set_err(err, err_size, "Failed initializing sockets.");
    return NULL;
  }

  dp_sock_t s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == DP_INVALID_SOCK) {
    set_err(err, err_size, "Could not create loopback socket.");
    return NULL;
  }

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0) {
    sock_close(s);
    set_err(err, err_size, "Could not bind 127.0.0.1 callback listener.");
    return NULL;
  }

  socklen_t alen = (socklen_t)sizeof addr;
  if (getsockname(s, (struct sockaddr *)&addr, &alen) != 0) {
    sock_close(s);
    set_err(err, err_size, "Could not read bound callback port.");
    return NULL;
  }
  uint16_t port = ntohs(addr.sin_port);
  if (port < 1024u) {
    sock_close(s);
    set_err(err, err_size, "Loopback port below 1024.");
    return NULL;
  }
  if (listen(s, 4) != 0 || !sock_set_nonblock(s, 1)) {
    sock_close(s);
    set_err(err, err_size, "Could not listen on loopback socket.");
    return NULL;
  }

  dp_loopback_server *srv = (dp_loopback_server *)calloc(1u, sizeof *srv);
  if (!srv) {
    sock_close(s);
    return NULL;
  }
  srv->sock = s;
  srv->port = port;
  if (out_port) *out_port = port;
  return srv;
}

int dp_loopback_poll(
  dp_loopback_server *srv,
  char *out_code,
  size_t code_sz,
  char *out_state,
  size_t state_sz,
  char *out_error,
  size_t err_sz
) {
  if (out_code && code_sz) out_code[0] = '\0';
  if (out_state && state_sz) out_state[0] = '\0';
  if (out_error && err_sz) out_error[0] = '\0';
  if (!srv || srv->sock == DP_INVALID_SOCK) return 0;

  struct sockaddr_in peer;
  socklen_t plen = (socklen_t)sizeof peer;
  dp_sock_t client = accept(srv->sock, (struct sockaddr *)&peer, &plen);
  if (client == DP_INVALID_SOCK) return 0;

  (void)sock_set_nonblock(client, 0);
  sock_set_timeouts(client, 500);

  char reqbuf[2048];
  size_t rlen = 0u;
  while (rlen + 1u < sizeof reqbuf) {
    int n = sock_read_cb(&client, reqbuf + rlen, sizeof reqbuf - 1u - rlen);
    if (n <= 0) break;
    rlen += (size_t)n;
    reqbuf[rlen] = '\0';
    if (strstr(reqbuf, "\r\n\r\n") || strstr(reqbuf, "\n\n")) break;
  }
  reqbuf[rlen] = '\0';

  char *eol = strpbrk(reqbuf, "\r\n");
  if (eol) *eol = '\0';
  if (strncmp(reqbuf, "GET ", 4) != 0) {
    send_loopback_reply(client, 404, "Not found", "Return to Dreamports.");
    sock_close(client);
    return 0;
  }

  char *uri = reqbuf + 4;
  char *sp = strchr(uri, ' ');
  if (sp) *sp = '\0';

  if (strncmp(uri, "/callback?", 10) != 0) {
    send_loopback_reply(client, 404, "Not found", "Return to Dreamports.");
    sock_close(client);
    return 0;
  }

  const char *query = uri + 10;
  char error_param[128];
  extract_query_param(query, "error", error_param, sizeof error_param);
  if (error_param[0]) {
    send_loopback_reply(client, 200, "Sign-in cancelled", "You can close this tab and go back to Dreamports.");
    sock_close(client);
    sock_close(srv->sock);
    srv->sock = DP_INVALID_SOCK;
    set_err(out_error, err_sz, "Browser sign-in was cancelled.");
    return -1;
  }

  extract_query_param(query, "code", out_code, code_sz);
  extract_query_param(query, "state", out_state, state_sz);
  if (!out_code || !out_code[0] || !out_state || !out_state[0]) {
    send_loopback_reply(client, 400, "Missing sign-in code", "Close this tab and try again from Dreamports.");
    sock_close(client);
    sock_close(srv->sock);
    srv->sock = DP_INVALID_SOCK;
    set_err(out_error, err_sz, "Sign-in callback lacked code or state.");
    return -1;
  }

  send_loopback_reply(client, 200, "Signed in", "You can close this tab and go back to Dreamports.");
  sock_close(client);
  sock_close(srv->sock);
  srv->sock = DP_INVALID_SOCK;
  return 1;
}

void dp_loopback_close(dp_loopback_server *srv) {
  if (!srv) return;
  sock_close(srv->sock);
  free(srv);
}

/* --- A Page for the Player's Browser ------------------------------------------------------ */

#define PAGE_SERVED_MS 120000u

typedef struct page_server {
  dp_sock_t sock;
  char path[32];
  char *answer;     /* the page, with its headers before it */
  size_t answer_len;
  atomic_int stop;  /* asked of the thread */
  atomic_int taken; /* the thread's word: a browser has the whole page */
  atomic_int over;  /* the thread's word: it answers nobody any more */
#ifdef _WIN32
  HANDLE thread;
#else
  pthread_t thread;
#endif
} page_server;

static page_server *s_page;

uint64_t dp_net_clock_ms(void) {
#ifdef _WIN32
  return (uint64_t)GetTickCount64();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
#endif
}

void dp_net_rest_ms(int ms) {
#ifdef _WIN32
  Sleep((DWORD)ms);
#else
  struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
  (void)nanosleep(&ts, NULL);
#endif
}

/** Whether somebody asks at `s` within `ms`: 1, 0 when nobody does, or -1 when nobody can any more. */
static int sock_asked(dp_sock_t s, int ms) {
#ifdef _WIN32
  WSAPOLLFD p;
  memset(&p, 0, sizeof p);
  p.fd = s;
  p.events = POLLRDNORM;
  int n = WSAPoll(&p, 1, ms);
  return n > 0 ? 1 : (n == 0 ? 0 : -1);
#else
  struct pollfd p = { s, POLLIN, 0 };
  int n = poll(&p, 1, ms);
  return n > 0 ? 1 : ((n == 0 || errno == EINTR) ? 0 : -1);
#endif
}

static void answer_browser(page_server *srv, dp_sock_t client) {
  (void)sock_set_nonblock(client, 0);
  sock_set_timeouts(client, 1000);

  /* The whole request is read, though its first line says it all: closing on one still being read would take the
     answer back. A browser also opens connections it may not use, which say nothing. */
  char line[128];
  size_t llen = 0u, total = 0u;
  int ended = 0, line_over = 0;
  const uint64_t until = dp_net_clock_ms() + 3000u;
  while (ended < 2 && total < 65536u && dp_net_clock_ms() < until) {
    char part[1024];
    int n = sock_read_cb(&client, part, sizeof part);
    if (n == -2) continue;
    if (n <= 0) return;
    total += (size_t)n;
    for (int i = 0; i < n && ended < 2; i++) {
      if (part[i] == '\n') {
        ended++;
        line_over = 1;
      } else if (part[i] != '\r') {
        ended = 0;
        if (!line_over && llen + 1u < sizeof line) line[llen++] = part[i];
      }
    }
  }
  line[llen] = '\0';

  size_t plen = strlen(srv->path);
  if (strncmp(line, "GET ", 4u) != 0 || strncmp(line + 4, srv->path, plen) != 0 || line[4u + plen] != ' ') {
    send_loopback_reply(client, 404, "Not found", "Return to Dreamports.");
    return;
  }
  size_t sent = 0u;
  while (sent < srv->answer_len && !atomic_load(&srv->stop)) {
    size_t left = srv->answer_len - sent;
    int n = sock_write_cb(&client, srv->answer + sent, left < 65536u ? left : 65536u);
    if (n < 0) return;
    sent += (size_t)n;
  }
  if (sent == srv->answer_len) atomic_store(&srv->taken, 1);
}

static void serve_until_over(page_server *srv) {
  const uint64_t until = dp_net_clock_ms() + PAGE_SERVED_MS;
  while (!atomic_load(&srv->stop) && dp_net_clock_ms() < until) {
    int asked = sock_asked(srv->sock, 100);
    if (asked < 0) break;
    if (!asked) continue;
    dp_sock_t client = accept(srv->sock, NULL, NULL);
    if (client == DP_INVALID_SOCK) continue;
    answer_browser(srv, client);
    sock_close(client);
  }
  atomic_store(&srv->over, 1);
}

#ifdef _WIN32
static unsigned __stdcall page_thread_main(void *arg) {
  serve_until_over((page_server *)arg);
  return 0u;
}
#else
static void *page_thread_main(void *arg) {
  serve_until_over((page_server *)arg);
  return NULL;
}
#endif

static void free_page(page_server *srv) {
  if (!srv) return;
  sock_close(srv->sock);
  free(srv->answer);
  free(srv);
}

int dp_net_serve_page(const char *page, size_t len, char *out_url, size_t out_url_size, char *err, size_t err_size) {
  if (out_url && out_url_size) out_url[0] = '\0';
  if (!page || !len || !out_url) return 0;
  (void)dp_net_serve_end(0);

  uint16_t port = 0;
  dp_loopback_server *listener = dp_loopback_start(&port, err, err_size);
  if (!listener) return 0;
  page_server *srv = (page_server *)calloc(1u, sizeof *srv);
  if (!srv) {
    dp_loopback_close(listener);
    set_err(err, err_size, "Out of memory.");
    return 0;
  }
  srv->sock = listener->sock;
  free(listener);
  atomic_init(&srv->stop, 0);
  atomic_init(&srv->taken, 0);
  atomic_init(&srv->over, 0);

  uint8_t word[16];
  srv->path[0] = '/';
  if (!dp_net_random_bytes(word, sizeof word) ||
      !dp_net_base64url_encode(word, sizeof word, srv->path + 1, sizeof srv->path - 1u)) {
    free_page(srv);
    set_err(err, err_size, "Could not make the page's address.");
    return 0;
  }

  /* A site knows a page of this computer by its origin, which `no-referrer` would hide from it. */
  char head[512];
  int hlen = snprintf(
    head, sizeof head,
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/html; charset=utf-8\r\n"
    "Content-Length: %lu\r\n"
    "Cache-Control: no-store\r\n"
    "Referrer-Policy: strict-origin\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'\r\n"
    "Connection: close\r\n\r\n",
    (unsigned long)len
  );
  int ulen = snprintf(out_url, out_url_size, "http://127.0.0.1:%u%s", (unsigned)port, srv->path);
  srv->answer = (hlen > 0 && (size_t)hlen < sizeof head) ? (char *)malloc((size_t)hlen + len) : NULL;
  if (!srv->answer || ulen <= 0 || (size_t)ulen >= out_url_size) {
    free_page(srv);
    out_url[0] = '\0';
    set_err(err, err_size, "Could not make the page.");
    return 0;
  }
  memcpy(srv->answer, head, (size_t)hlen);
  memcpy(srv->answer + hlen, page, len);
  srv->answer_len = (size_t)hlen + len;

#ifdef _WIN32
  srv->thread = (HANDLE)_beginthreadex(NULL, 0, page_thread_main, srv, 0, NULL);
  int started = srv->thread != NULL;
#else
  int started = pthread_create(&srv->thread, NULL, page_thread_main, srv) == 0;
#endif
  if (!started) {
    free_page(srv);
    out_url[0] = '\0';
    set_err(err, err_size, "Could not start serving the page.");
    return 0;
  }
  s_page = srv;
  return 1;
}

int dp_net_serve_end(int wait_ms) {
  page_server *srv = s_page;
  if (!srv) return 1;
  s_page = NULL;
  const uint64_t until = dp_net_clock_ms() + (uint64_t)(wait_ms > 0 ? wait_ms : 0);
  while (!atomic_load(&srv->taken) && !atomic_load(&srv->over) && dp_net_clock_ms() < until) dp_net_rest_ms(20);
  atomic_store(&srv->stop, 1);
#ifdef _WIN32
  (void)WaitForSingleObject(srv->thread, INFINITE);
  CloseHandle(srv->thread);
#else
  (void)pthread_join(srv->thread, NULL);
#endif
  int taken = atomic_load(&srv->taken);
  free_page(srv);
  return taken;
}
