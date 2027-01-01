/* The launcher's threads in a browser, in the place of the C library's, which has none there (threads.c): put before every
 * file of the launcher's. SPDX-License-Identifier: MIT */
#ifndef DREAMPORTS_LAUNCHER_WEB_THREADS_H
#define DREAMPORTS_LAUNCHER_WEB_THREADS_H
#include <pthread.h>

typedef struct web_thread web_thread;
typedef struct { int held; } web_mutex;
typedef struct { int told; } web_cond;
typedef int web_once;
int web_thread_create(web_thread **out, const void *how, void *(*run)(void *), void *with);
int web_thread_join(web_thread *thread, void **out);
int web_thread_detach(web_thread *thread);
int web_mutex_start(web_mutex *m, const void *how);
int web_mutex_end(web_mutex *m);
int web_mutex_lock(web_mutex *m);
int web_mutex_unlock(web_mutex *m);
int web_cond_start(web_cond *c, const void *how);
int web_cond_end(web_cond *c);
int web_cond_wait(web_cond *c, web_mutex *m);
int web_cond_tell(web_cond *c);
int web_once_do(web_once *once, void (*run)(void));

#define pthread_t web_thread *
#define pthread_mutex_t web_mutex
#define pthread_cond_t web_cond
#define pthread_once_t web_once
#undef PTHREAD_MUTEX_INITIALIZER
#undef PTHREAD_COND_INITIALIZER
#undef PTHREAD_ONCE_INIT
#define PTHREAD_MUTEX_INITIALIZER { 0 }
#define PTHREAD_COND_INITIALIZER { 0 }
#define PTHREAD_ONCE_INIT 0
#define pthread_create web_thread_create
#define pthread_join web_thread_join
#define pthread_detach web_thread_detach
#define pthread_mutex_init web_mutex_start
#define pthread_mutex_destroy web_mutex_end
#define pthread_mutex_lock web_mutex_lock
#define pthread_mutex_unlock web_mutex_unlock
#define pthread_cond_init web_cond_start
#define pthread_cond_destroy web_cond_end
#define pthread_cond_wait web_cond_wait
#define pthread_cond_signal web_cond_tell
#define pthread_once web_once_do
#endif
