/* A browser's build has no setjmp. The scenes use it only to leave a drawing when memory runs out, and here that stops
 * the launcher instead. SPDX-License-Identifier: MIT */
#ifndef DREAMPORTS_LAUNCHER_WEB_SETJMP_H
#define DREAMPORTS_LAUNCHER_WEB_SETJMP_H
#include <stdlib.h>
typedef int jmp_buf[1];
#define setjmp(buf) ((void)(buf), 0)
#define longjmp(buf, value) ((void)(buf), (void)(value), abort())
#endif
