/* What a computer has and a browser doesn't, put before every file of the launcher's (build.mjs): sockets, which none can
 * be opened of, and another program to start, which never does. SPDX-License-Identifier: MIT */
#ifndef DREAMPORTS_LAUNCHER_WEB_COMPUTER_H
#define DREAMPORTS_LAUNCHER_WEB_COMPUTER_H
#include <errno.h>
#include <stddef.h>
#include <sys/socket.h>
#include <sys/types.h>
#include "threads.h"
#ifndef SO_RCVTIMEO
#define SO_RCVTIMEO 66
#define SO_SNDTIMEO 67
#endif
#ifndef SO_REUSEADDR
#define SO_REUSEADDR 2
#endif
#ifndef SO_ERROR
#define SO_ERROR 4
#endif
#ifndef SOMAXCONN
#define SOMAXCONN 128
#endif
/* bytes nobody can guess, which the page's own are (random_get) */
int getentropy(void *out, size_t size);
static inline ssize_t web_random(void *out, size_t size) {
  size_t part = size > 256u ? 256u : size;
  return getentropy(out, part) == 0 ? (ssize_t)part : -1;
}
#define getrandom(out, size, flags) ((void)(flags), web_random((out), (size)))
static inline int web_no_socket(void) { errno = ENOSYS; return -1; }
#define socket(domain, type, protocol) ((void)(domain), (void)(type), (void)(protocol), web_no_socket())
#define setsockopt(s, level, name, value, size) ((void)(s), (void)(value), web_no_socket())
#define getsockopt(s, level, name, value, size) ((void)(s), (void)(value), (void)(size), web_no_socket())
#define connect(s, address, size) ((void)(s), (void)(address), web_no_socket())
#define bind(s, address, size) ((void)(s), (void)(address), web_no_socket())
#define listen(s, most) ((void)(s), web_no_socket())
#define accept(s, address, size) ((void)(s), web_no_socket())
#define getsockname(s, address, size) ((void)(s), (void)(address), (void)(size), web_no_socket())
#define execv(path, words) ((void)(path), (void)(words), web_no_socket())
#endif
