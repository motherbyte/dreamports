/* A browser has no sockets: every request goes through the page (net.c), and a look for an address finds none.
 * SPDX-License-Identifier: MIT */
#ifndef DREAMPORTS_LAUNCHER_WEB_NETDB_H
#define DREAMPORTS_LAUNCHER_WEB_NETDB_H
#include <sys/socket.h>
struct addrinfo {
  int ai_flags, ai_family, ai_socktype, ai_protocol;
  socklen_t ai_addrlen;
  struct sockaddr *ai_addr;
  char *ai_canonname;
  struct addrinfo *ai_next;
};
static inline int getaddrinfo(const char *host, const char *port, const struct addrinfo *hints, struct addrinfo **out) {
  (void)host; (void)port; (void)hints;
  *out = NULL;
  return -1;
}
static inline void freeaddrinfo(struct addrinfo *ai) { (void)ai; }
static inline const char *gai_strerror(int code) { (void)code; return "no sockets in a browser"; }
#endif
