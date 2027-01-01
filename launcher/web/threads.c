/*
 * Threads in a browser (threads.h). Each has a stack of its own, and the page goes from one to another whenever the one
 * that runs waits: for a frame, a file, an answer, or another thread (launcher.js). Only one ever runs, so what none of
 * them waits in the middle of needs no lock; what they do wait in the middle of is locked as on a computer.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdlib.h>
#include <string.h>

#define THREAD(name) __attribute__((import_module("thread"), import_name(#name)))
/** Starts `web_thread_run(thread)` on a stack of its own, once the one that runs now waits: 1, or 0. */
THREAD(start) extern int web_thread_start(void *thread);
/** Waits until `web_wake` is called for `at`, unless it no longer holds `was`. */
THREAD(sleep) extern void web_sleep(const int *at, int was);
THREAD(wake) extern void web_wake(const int *at);
/** Lets the others go on, when this has run for long and isn't the launcher's first. */
THREAD(rest) extern void web_rest(void);

struct web_thread {
  void *(*run)(void *);
  void *with;
  void *out;
  int over;
  int let_go;
};

__attribute__((export_name("web_thread_run"))) void web_thread_run(web_thread *thread) {
  thread->out = thread->run(thread->with);
  thread->over = 1;
  web_wake(&thread->over);
  if (thread->let_go) free(thread);
}

int web_thread_create(web_thread **out, const void *how, void *(*run)(void *), void *with) {
  (void)how;
  web_thread *thread = (web_thread *)calloc(1, sizeof *thread);
  if (!thread) return 12;
  thread->run = run;
  thread->with = with;
  if (!web_thread_start(thread)) {
    free(thread);
    return 11;
  }
  *out = thread;
  return 0;
}
int web_thread_join(web_thread *thread, void **out) {
  while (!thread->over) web_sleep(&thread->over, 0);
  if (out) *out = thread->out;
  free(thread);
  return 0;
}
int web_thread_detach(web_thread *thread) {
  if (thread->over) free(thread);
  else thread->let_go = 1;
  return 0;
}

int web_mutex_start(web_mutex *m, const void *how) { (void)how; m->held = 0; return 0; }
int web_mutex_end(web_mutex *m) { (void)m; return 0; }
int web_mutex_lock(web_mutex *m) {
  while (m->held) web_sleep(&m->held, 1);
  m->held = 1;
  return 0;
}
int web_mutex_unlock(web_mutex *m) {
  m->held = 0;
  web_wake(&m->held);
  web_rest();
  return 0;
}
int web_cond_start(web_cond *c, const void *how) { (void)how; c->told = 0; return 0; }
int web_cond_end(web_cond *c) { (void)c; return 0; }
int web_cond_wait(web_cond *c, web_mutex *m) {
  int was = c->told;
  m->held = 0;
  web_wake(&m->held);
  while (c->told == was) web_sleep(&c->told, was);
  return web_mutex_lock(m);
}
int web_cond_tell(web_cond *c) {
  c->told++;
  web_wake(&c->told);
  return 0;
}
int web_once_do(web_once *once, void (*run)(void)) {
  if (!*once) {
    *once = 1;
    run();
  }
  return 0;
}
