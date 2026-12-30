/*
 * A game in a process of its own (apart.h): the memory both sides share, the launcher's functions that ask, and the
 * game's side that answers, on Linux, macOS and Windows.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#if defined(_WIN32) && (!defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0602)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0602
#endif

#include "apart.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The shared memory is a wide stretch of addresses of which only what's touched takes room, so it needs 64 bits. */
#if UINTPTR_MAX > 0xFFFFFFFFu && \
  (defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__))
#define CAN_RUN_APART 1
#endif

#ifndef CAN_RUN_APART

int dp_apart_start(dp_loaded_module *mod, const char *module_path, char *error_buf, size_t error_size) {
  (void)mod;
  (void)module_path;
  if (error_buf && error_size) snprintf(error_buf, error_size, "a game can't run in a process of its own here");
  return 0;
}

int dp_apart_main(int argc, char **argv) {
  (void)argc;
  (void)argv;
  return -1;
}

#else

#include <signal.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/prctl.h>
#else
#include <mach-o/dyld.h>
#endif
extern char **environ;
#endif

#define APART_ARG "--game-apart"
#define APART_MAGIC 0x54524150u /* PART */
#define TEXT_MOST 4096
#define PARTS_MOST 4

/* Where each thing is in the shared memory. */
#define MB ((size_t)1 << 20)
#define SOUND_AT ((size_t)1 * MB)
#define SOUND_ROOM ((size_t)3 * MB)
#define FRAME_AT (SOUND_AT + SOUND_ROOM)
#define FRAME_ROOM ((size_t)64 * MB)
#define LIST_AT (FRAME_AT + FRAME_ROOM)
#define LIST_ROOM ((size_t)128 * MB)
#define SAVE_AT (LIST_AT + LIST_ROOM)
#define SAVE_ROOM ((size_t)64 * MB)
#define STATE_AT (SAVE_AT + SAVE_ROOM)
#define STATE_ROOM ((size_t)512 * MB)
#define SHARED_SIZE (STATE_AT + STATE_ROOM)
#define PAGE ((size_t)4096)
#define SOUND_MOST ((int)(SOUND_ROOM / (2u * sizeof(float))))

/* What the launcher asks, a byte each; the game's side says DONE, or TOLD when a hook has news, which waits for GO_ON. */
enum {
  ASK_SAVE_PATH = 1, ASK_SAVE_NOTIFY, ASK_UNLOCK_NOTIFY, ASK_START_POINT, ASK_ATTACH, ASK_ATTACHED, ASK_EXTRA_AVAILABLE,
  ASK_EXTRA_GET, ASK_EXTRA_SET, ASK_SOUND_RATE, ASK_START, ASK_STEP, ASK_DRAW, ASK_SOUND, ASK_CLEAR_ERROR, ASK_VIEW,
  ASK_EXTRAS_SUPPORTED, ASK_RUMBLE, ASK_LIST, ASK_STATE, ASK_STATE_BACK, ASK_SHUTDOWN,
  DONE = 100, TOLD, GO_ON
};

typedef struct shared {
  uint32_t magic;
  uint32_t size;
  uint32_t shared_mb;
  uint32_t abi;
  int32_t allow_unsigned;
  int32_t launcher_pid;
  uint8_t pubkey[32];
  char module_path[TEXT_MOST];

  /* the question */
  int32_t number[2];
  int32_t has_input;
  dp_input input;
  char text[2][TEXT_MOST];

  /* the answer, and how the game is after every one */
  int32_t answer;
  int32_t stopped;
  int32_t has_error;
  uint32_t saves_written;
  uint32_t saves_failed;
  char error[TEXT_MOST];
  int32_t frame_width, frame_height, frame_stride;
  dp_draw_list_view list;
  uint8_t small_motor, large_motor;
  uint64_t part_size[PARTS_MOST];

  /* a hook's news: a save's size, or -1 for an achievement, whose id is `told_id` */
  int64_t told_size;
  char told_id[256];

  /* the signal, or Windows' code, the game's side died of */
  volatile uint32_t died_of;
} shared;

_Static_assert(sizeof(shared) <= SOUND_AT, "the questions and answers fit before the sound");

typedef struct link_ends {
#if defined(_WIN32)
  HANDLE in, out;
#else
  int fd;
#endif
} link_ends;

static void say_why(char *buf, size_t size, const char *text) {
  if (buf && size) snprintf(buf, size, "%s", text);
}

/* Windows gives a page of the shared memory room only once either side asks for it; elsewhere touching it is enough. */
static int make_room(uint8_t *base, size_t at, size_t size) {
#if defined(_WIN32)
  return size == 0u || VirtualAlloc(base + at, size, MEM_COMMIT, PAGE_READWRITE) != NULL;
#else
  (void)base;
  (void)at;
  (void)size;
  return 1;
#endif
}

static int send_byte(link_ends *link, uint8_t byte) {
#if defined(_WIN32)
  DWORD sent = 0u;
  return WriteFile(link->out, &byte, 1u, &sent, NULL) && sent == 1u;
#else
  for (;;) {
#if defined(MSG_NOSIGNAL)
    ssize_t n = send(link->fd, &byte, 1u, MSG_NOSIGNAL);
#else
    ssize_t n = send(link->fd, &byte, 1u, 0);
#endif
    if (n == 1) return 1;
    if (n < 0 && errno == EINTR) continue;
    return 0;
  }
#endif
}

/* The other side's next byte, or -1 once it is gone. */
static int next_byte(link_ends *link) {
  uint8_t byte = 0u;
#if defined(_WIN32)
  DWORD got = 0u;
  return ReadFile(link->in, &byte, 1u, &got, NULL) && got == 1u ? (int)byte : -1;
#else
  for (;;) {
    ssize_t n = recv(link->fd, &byte, 1u, 0);
    if (n == 1) return (int)byte;
    if (n < 0 && errno == EINTR) continue;
    return -1;
  }
#endif
}

/* ---- the launcher's side ---- */

static struct {
  int on;
  int lost;
  int forgiven; /* the crash was shown, so it's no longer news */
  int crashed; /* it died of a fault, rather than ending by itself */
  int asking;
  dp_loaded_module *mod;
  const dp_module_api *own; /* the launcher's own copy of the library, asked only for its info */
  uint8_t *base;
  shared *sh;
  link_ends link;
#if defined(_WIN32)
  HANDLE process, job, mapping;
#else
  pid_t pid;
#endif
  dp_save_notify_fn save_hook;
  void *save_with;
  dp_unlock_notify_fn unlock_hook;
  void *unlock_with;
  char crash[160];
} apart;

/* Waits for the game's process to be gone, ending it when it isn't after 2 seconds, and says how it went. */
static void collect(char *out, size_t size) {
  uint32_t died_of = apart.sh ? apart.sh->died_of : 0u;
#if defined(_WIN32)
  DWORD code = 0u;
  if (WaitForSingleObject(apart.process, 2000u) != WAIT_OBJECT_0) {
    (void)TerminateProcess(apart.process, 1u);
    (void)WaitForSingleObject(apart.process, 2000u);
  }
  (void)GetExitCodeProcess(apart.process, &code);
  apart.crashed = died_of != 0u;
  if (died_of) snprintf(out, size, DP_APART_CRASHED " (Windows error 0x%08lX).", (unsigned long)died_of);
  else snprintf(out, size, DP_APART_CRASHED " (it ended with code %lu).", (unsigned long)code);
#else
  int status = 0;
  pid_t got = 0;
  for (int i = 0; i < 200; i++) {
    got = waitpid(apart.pid, &status, WNOHANG);
    if (got == apart.pid || (got < 0 && errno != EINTR)) break;
    struct timespec nap = { 0, i < 10 ? 1000000L : 10000000L };
    (void)nanosleep(&nap, NULL);
  }
  if (got == 0) {
    (void)kill(apart.pid, SIGKILL);
    while ((got = waitpid(apart.pid, &status, 0)) < 0 && errno == EINTR) {}
  }
  if (!died_of && got == apart.pid && WIFSIGNALED(status)) died_of = (uint32_t)WTERMSIG(status);
  apart.crashed = died_of != 0u;
  if (died_of) snprintf(out, size, DP_APART_CRASHED " (signal %u).", (unsigned)died_of);
  else snprintf(out, size, DP_APART_CRASHED " (it ended with code %d).", got == apart.pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1);
#endif
}

/* The game's process is gone though nobody ended it. */
static void lose(void) {
  if (apart.lost) return;
  apart.lost = 1;
  collect(apart.crash, sizeof apart.crash);
  if (apart.mod) {
    apart.mod->state_fn = NULL;
    apart.mod->state_restored_fn = NULL;
  }
}

/* Waits for the answer to the question asked, handing the hooks' news on as it comes. */
static int answered(void) {
  for (;;) {
    int byte = next_byte(&apart.link);
    if (byte == DONE) return 1;
    if (byte != TOLD) break;
    int64_t size = apart.sh->told_size;
    if (size < 0) {
      char id[sizeof apart.sh->told_id];
      memcpy(id, apart.sh->told_id, sizeof id);
      id[sizeof id - 1u] = '\0';
      if (apart.unlock_hook) apart.unlock_hook(id, apart.unlock_with);
    } else if ((uint64_t)size <= SAVE_ROOM && apart.save_hook) {
      apart.save_hook(apart.base + SAVE_AT, (uint32_t)size, apart.save_with);
    }
    if (!send_byte(&apart.link, GO_ON)) break;
  }
  lose();
  return 0;
}

/* Asks the game's process one thing. Returns 1 once it answered, or 0 when it's gone. */
static int ask(uint8_t what) {
  if (!apart.on || apart.lost || apart.asking) return 0;
  apart.asking = 1;
  int ok;
  if (send_byte(&apart.link, what)) {
    ok = answered();
  } else {
    lose();
    ok = 0;
  }
  apart.asking = 0;
  return ok;
}

static int ask_for(uint8_t what) { return ask(what) ? apart.sh->answer : 0; }

static int put_text(int at, const char *text) {
  if (!apart.on || apart.lost || apart.asking) return 0;
  size_t length = text ? strlen(text) : 0u;
  if (length >= TEXT_MOST) return 0;
  memcpy(apart.sh->text[at], text ? text : "", length + 1u);
  return 1;
}

static const dp_module_info *far_info(void) { return apart.own->info(); }

static int far_set_save_path(const char *path) {
  return path && put_text(0, path) ? ask_for(ASK_SAVE_PATH) : 0;
}

static void far_set_save_notify(dp_save_notify_fn hook, void *userdata) {
  apart.save_hook = hook;
  apart.save_with = userdata;
  if (!apart.on || apart.lost || apart.asking) return;
  apart.sh->number[0] = hook != NULL;
  (void)ask(ASK_SAVE_NOTIFY);
}

static void far_set_unlock_notify(dp_unlock_notify_fn hook, void *userdata) {
  apart.unlock_hook = hook;
  apart.unlock_with = userdata;
  if (!apart.on || apart.lost || apart.asking) return;
  apart.sh->number[0] = hook != NULL;
  (void)ask(ASK_UNLOCK_NOTIFY);
}

static uint32_t far_saves_written(void) { return apart.sh->saves_written; }
static uint32_t far_saves_failed(void) { return apart.sh->saves_failed; }

static void far_set_start_point(const char *words) {
  if (put_text(0, words)) (void)ask(ASK_START_POINT);
}

static int far_attach_copy(const char *slot_id, const char *path) {
  return put_text(0, slot_id) && put_text(1, path) ? ask_for(ASK_ATTACH) : 0;
}

static int far_copy_attached(const char *slot_id) { return put_text(0, slot_id) ? ask_for(ASK_ATTACHED) : 0; }
static int far_extra_available(const char *id) { return put_text(0, id) ? ask_for(ASK_EXTRA_AVAILABLE) : 0; }
static int far_extra_get(const char *id) { return put_text(0, id) && ask(ASK_EXTRA_GET) ? apart.sh->answer : -1; }

static int far_extra_set(const char *id, int enabled) {
  if (!put_text(0, id)) return 0;
  apart.sh->number[0] = enabled;
  return ask_for(ASK_EXTRA_SET);
}

static void far_sound_set_rate(int rate, int raw) {
  if (!apart.on || apart.lost || apart.asking) return;
  apart.sh->number[0] = rate;
  apart.sh->number[1] = raw;
  (void)ask(ASK_SOUND_RATE);
}

static int far_start(void) { return ask_for(ASK_START); }

static int far_step(const dp_input *input) {
  if (!apart.on || apart.lost || apart.asking) return 0;
  apart.sh->has_input = input != NULL;
  if (input) apart.sh->input = *input;
  return ask_for(ASK_STEP);
}

static int far_draw(dp_frame *out_frame) {
  if (!out_frame || !ask_for(ASK_DRAW)) return 0;
  int width = apart.sh->frame_width, height = apart.sh->frame_height, stride = apart.sh->frame_stride;
  if (width <= 0 || height <= 0 || stride < width || (uint64_t)stride * (uint64_t)height > FRAME_ROOM / 4u) return 0;
  out_frame->pixels = (const uint32_t *)(const void *)(apart.base + FRAME_AT);
  out_frame->width = width;
  out_frame->height = height;
  out_frame->stride_pixels = stride;
  return 1;
}

static int far_sound_render(float *left, float *right, int count) {
  if (count < 0 || (count > 0 && (!left || !right)) || !apart.on || apart.lost || apart.asking) return 0;
  const float *made = (const float *)(const void *)(apart.base + SOUND_AT);
  int done = 0;
  do {
    int now = count - done < SOUND_MOST ? count - done : SOUND_MOST;
    apart.sh->number[0] = now;
    if (!ask_for(ASK_SOUND)) return 0;
    if (now > 0) {
      memcpy(left + done, made, (size_t)now * sizeof(float));
      memcpy(right + done, made + SOUND_MOST, (size_t)now * sizeof(float));
    }
    done += now;
  } while (done < count);
  return 1;
}

static int far_stopped(void) { return apart.lost || apart.sh->stopped; }

static const char *far_last_error(void) {
  if (apart.lost) return apart.forgiven ? NULL : apart.crash;
  if (!apart.sh->has_error) return NULL;
  apart.sh->error[TEXT_MOST - 1] = '\0';
  return apart.sh->error;
}

static void far_clear_error(void) {
  if (apart.lost) apart.forgiven = 1;
  else (void)ask(ASK_CLEAR_ERROR);
}

static int far_set_view(int width, int height) {
  if (!apart.on || apart.lost || apart.asking) return 0;
  apart.sh->number[0] = width;
  apart.sh->number[1] = height;
  return ask_for(ASK_VIEW);
}

static int far_extras_supported(void) { return ask_for(ASK_EXTRAS_SUPPORTED); }

static int far_rumble(uint8_t *out_small, uint8_t *out_large) {
  int has = ask_for(ASK_RUMBLE);
  if (out_small) *out_small = has ? apart.sh->small_motor : 0u;
  if (out_large) *out_large = has ? apart.sh->large_motor : 0u;
  return has;
}

static int far_draw_list(dp_draw_list_view *out_view) {
  if (!out_view) return 0;
  memset(out_view, 0, sizeof *out_view);
  if (!ask_for(ASK_LIST)) return 0;
  dp_draw_list_view view = apart.sh->list;
  if (view.byte_size > LIST_ROOM) return 0;
  view.bytes = view.byte_size ? apart.base + LIST_AT : NULL;
  view.gpu_frame = NULL;
  *out_view = view;
  return 1;
}

static int far_state(dp_state_part *out_parts, int max_parts) {
  if (!out_parts || max_parts <= 0 || !apart.on || apart.lost || apart.asking) return 0;
  apart.sh->number[0] = max_parts < PARTS_MOST ? max_parts : PARTS_MOST;
  int count = ask_for(ASK_STATE);
  if (count <= 0 || count > max_parts || count > PARTS_MOST) return 0;
  size_t at = 0u;
  for (int i = 0; i < count; i++) {
    uint64_t size = apart.sh->part_size[i];
    if (size > STATE_ROOM - at) return 0;
    out_parts[i].bytes = apart.base + STATE_AT + at;
    out_parts[i].size = size;
    at += ((size_t)size + PAGE - 1u) / PAGE * PAGE;
    if (at > STATE_ROOM) at = STATE_ROOM;
  }
  return count;
}

static void far_state_restored(void) { (void)ask(ASK_STATE_BACK); }

static void let_go(void) {
#if defined(_WIN32)
  if (apart.link.in) CloseHandle(apart.link.in);
  if (apart.link.out) CloseHandle(apart.link.out);
  if (apart.process) CloseHandle(apart.process);
  if (apart.job) CloseHandle(apart.job);
  if (apart.base) UnmapViewOfFile(apart.base);
  if (apart.mapping) CloseHandle(apart.mapping);
#else
  if (apart.link.fd > 0) close(apart.link.fd);
  if (apart.base) munmap(apart.base, SHARED_SIZE);
#endif
  memset(&apart, 0, sizeof apart);
}

static void far_shutdown(void) {
  if (!apart.on) return;
  if (ask(ASK_SHUTDOWN)) {
    char how[160];
    collect(how, sizeof how);
  }
  let_go();
}

static const dp_module_api far_api = {
  .abi_version = DP_MODULE_ABI_VERSION,
  .struct_size = (uint32_t)sizeof(dp_module_api),
  .info = far_info,
  .set_save_path = far_set_save_path,
  .set_save_notify = far_set_save_notify,
  .set_unlock_notify = far_set_unlock_notify,
  .saves_written = far_saves_written,
  .saves_failed = far_saves_failed,
  .set_start_point = far_set_start_point,
  .attach_copy = far_attach_copy,
  .copy_attached = far_copy_attached,
  .extra_available = far_extra_available,
  .extra_get = far_extra_get,
  .extra_set = far_extra_set,
  .sound_set_rate = far_sound_set_rate,
  .start = far_start,
  .step = far_step,
  .draw = far_draw,
  .sound_render = far_sound_render,
  .stopped = far_stopped,
  .last_error = far_last_error,
  .clear_error = far_clear_error,
  .shutdown = far_shutdown,
};

static void fill_shared(shared *sh, const char *module_path) {
  const dp_verify_policy *policy = dp_verify_global_policy();
  memset(sh, 0, sizeof *sh);
  sh->magic = APART_MAGIC;
  sh->size = (uint32_t)sizeof *sh;
  sh->shared_mb = (uint32_t)(SHARED_SIZE / MB);
  sh->abi = DP_MODULE_ABI_VERSION;
  sh->allow_unsigned = policy->allow_unsigned;
  memcpy(sh->pubkey, policy->pubkey, sizeof sh->pubkey);
#if !defined(_WIN32)
  sh->launcher_pid = (int32_t)getpid();
#endif
  snprintf(sh->module_path, sizeof sh->module_path, "%s", module_path);
}

#if defined(_WIN32)

/* The launcher started again with only the memory, its two ends of the pipes and stderr handed to it. */
static int start_process(char *why, size_t why_size) {
  SECURITY_ATTRIBUTES handed = { sizeof handed, NULL, TRUE };
  HANDLE child_in = NULL, child_out = NULL, child_err = NULL;
  LPPROC_THREAD_ATTRIBUTE_LIST list = NULL;
  WCHAR *exe = NULL;
  int ok = 0;
  if (!CreatePipe(&child_in, &apart.link.out, &handed, 0u) || !CreatePipe(&apart.link.in, &child_out, &handed, 0u) ||
      !SetHandleInformation(apart.link.out, HANDLE_FLAG_INHERIT, 0u) ||
      !SetHandleInformation(apart.link.in, HANDLE_FLAG_INHERIT, 0u)) goto done;
  exe = (WCHAR *)malloc(32768u * sizeof(WCHAR));
  if (!exe) goto done;
  DWORD length = GetModuleFileNameW(NULL, exe, 32768u);
  if (length == 0u || length >= 32768u) goto done;

  HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
  if (err && err != INVALID_HANDLE_VALUE) {
    (void)DuplicateHandle(GetCurrentProcess(), err, GetCurrentProcess(), &child_err, 0u, TRUE, DUPLICATE_SAME_ACCESS);
  }
  HANDLE given[4] = { child_in, child_out, apart.mapping, child_err };
  SIZE_T need = 0u;
  (void)InitializeProcThreadAttributeList(NULL, 1u, 0u, &need);
  list = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(need);
  if (!list) goto done;
  if (!InitializeProcThreadAttributeList(list, 1u, 0u, &need)) {
    free(list);
    list = NULL;
    goto done;
  }
  if (!UpdateProcThreadAttribute(list, 0u, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, given,
                                 (child_err ? 4u : 3u) * sizeof(HANDLE), NULL, NULL)) goto done;

  STARTUPINFOEXW si;
  memset(&si, 0, sizeof si);
  si.StartupInfo.cb = sizeof si;
  si.lpAttributeList = list;
  if (child_err) {
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdError = child_err;
  }
  WCHAR command[256];
  if (swprintf(command, 256u, L"dreamports-game " L"--game-apart" L" %llx %llx %llx", (unsigned long long)(uintptr_t)child_in,
               (unsigned long long)(uintptr_t)child_out, (unsigned long long)(uintptr_t)apart.mapping) < 0) goto done;
  PROCESS_INFORMATION pi;
  memset(&pi, 0, sizeof pi);
  if (!CreateProcessW(exe, command, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
                      NULL, NULL, &si.StartupInfo, &pi)) goto done;
  apart.process = pi.hProcess;
  /* the game's process never outlives the launcher's, however that one ends */
  apart.job = CreateJobObjectW(NULL, NULL);
  if (apart.job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit;
    memset(&limit, 0, sizeof limit);
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    (void)SetInformationJobObject(apart.job, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    (void)AssignProcessToJobObject(apart.job, pi.hProcess);
  }
  (void)ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  ok = 1;

done:
  if (!ok) snprintf(why, why_size, "the game's process didn't start (Windows error %lu)", (unsigned long)GetLastError());
  if (list) {
    DeleteProcThreadAttributeList(list);
    free(list);
  }
  free(exe);
  if (child_in) CloseHandle(child_in);
  if (child_out) CloseHandle(child_out);
  if (child_err) CloseHandle(child_err);
  return ok;
}

static int make_shared(char *why, size_t why_size) {
  SECURITY_ATTRIBUTES handed = { sizeof handed, NULL, TRUE };
  uint64_t size = SHARED_SIZE;
  apart.mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &handed, PAGE_READWRITE | SEC_RESERVE, (DWORD)(size >> 32), (DWORD)size, NULL);
  if (apart.mapping) apart.base = (uint8_t *)MapViewOfFile(apart.mapping, FILE_MAP_ALL_ACCESS, 0u, 0u, 0u);
  if (apart.base && make_room(apart.base, 0u, sizeof(shared))) return 1;
  snprintf(why, why_size, "no memory to share with the game (Windows error %lu)", (unsigned long)GetLastError());
  return 0;
}

#else

/* The two numbers the game's side finds the memory and its end of the socket at. */
#define GAME_MEMORY_FD 3
#define GAME_LINK_FD 4

static int shared_fd = -1; /* open only while a process is being started */

static int make_shared(char *why, size_t why_size) {
  /* a limit on how big a file may be ends the process that asks for more */
  struct rlimit most;
  if (getrlimit(RLIMIT_FSIZE, &most) == 0 && most.rlim_cur != RLIM_INFINITY && (uint64_t)most.rlim_cur < (uint64_t)SHARED_SIZE) {
    snprintf(why, why_size, "the limit on a file's size leaves no memory to share with the game");
    return 0;
  }
#if defined(__linux__)
  shared_fd = memfd_create("dreamports-game", MFD_CLOEXEC);
#else
  char name[32];
  snprintf(name, sizeof name, "/dreamports-%d", (int)getpid());
  shared_fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
  if (shared_fd >= 0) {
    (void)shm_unlink(name);
    (void)fcntl(shared_fd, F_SETFD, FD_CLOEXEC);
  }
#endif
  if (shared_fd >= 0 && ftruncate(shared_fd, (off_t)SHARED_SIZE) == 0) {
    void *base = mmap(NULL, SHARED_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, shared_fd, 0);
    if (base != MAP_FAILED) {
      apart.base = (uint8_t *)base;
      return 1;
    }
  }
  snprintf(why, why_size, "no memory to share with the game: %s", strerror(errno));
  return 0;
}

static int start_process(char *why, size_t why_size) {
  int ends[2] = { -1, -1 }, memory = -1, theirs = -1, failed = 0;
#if defined(__linux__)
  const char *exe = "/proc/self/exe"; /* the program that is running, even when an update has replaced its file */
#else
  char exe[4096];
  uint32_t room = (uint32_t)sizeof exe;
  if (_NSGetExecutablePath(exe, &room) != 0) {
    snprintf(why, why_size, "the launcher's own path is too long");
    return 0;
  }
#endif
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends) != 0) {
    snprintf(why, why_size, "no way to talk to the game: %s", strerror(errno));
    return 0;
  }
  (void)fcntl(ends[0], F_SETFD, FD_CLOEXEC);
  (void)fcntl(ends[1], F_SETFD, FD_CLOEXEC);
#if defined(SO_NOSIGPIPE)
  int yes = 1;
  (void)setsockopt(ends[0], SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
  (void)setsockopt(ends[1], SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
  /* out of the way of the two numbers they are given in the game's process, so neither lands on the other */
  memory = fcntl(shared_fd, F_DUPFD_CLOEXEC, 10);
  theirs = fcntl(ends[1], F_DUPFD_CLOEXEC, 10);

  posix_spawn_file_actions_t files;
  posix_spawnattr_t how;
  sigset_t none, usual;
  sigemptyset(&none);
  sigemptyset(&usual);
  sigaddset(&usual, SIGPIPE);
  sigaddset(&usual, SIGCHLD);
  (void)posix_spawn_file_actions_init(&files);
  (void)posix_spawnattr_init(&how);
  failed = memory < 0 || theirs < 0 ? errno : posix_spawn_file_actions_adddup2(&files, memory, GAME_MEMORY_FD);
  if (!failed) failed = posix_spawn_file_actions_adddup2(&files, theirs, GAME_LINK_FD);
  if (!failed) failed = posix_spawnattr_setsigmask(&how, &none);
  if (!failed) failed = posix_spawnattr_setsigdefault(&how, &usual);
  if (!failed) failed = posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
  if (!failed) {
    char name[] = "dreamports-game", arg[] = APART_ARG;
    char *args[] = { name, arg, NULL };
    failed = posix_spawn(&apart.pid, exe, &files, &how, args, environ);
  }
  (void)posix_spawn_file_actions_destroy(&files);
  (void)posix_spawnattr_destroy(&how);
  if (memory >= 0) close(memory);
  if (theirs >= 0) close(theirs);
  close(ends[1]);
  if (failed) {
    close(ends[0]);
    apart.pid = 0;
    snprintf(why, why_size, "the game's process didn't start: %s", strerror(failed));
    return 0;
  }
  apart.link.fd = ends[0];
  return 1;
}

#endif

int dp_apart_start(dp_loaded_module *mod, const char *module_path, char *error_buf, size_t error_size) {
  if (!mod || !mod->api || !module_path || strlen(module_path) >= TEXT_MOST || apart.on) {
    say_why(error_buf, error_size, apart.on ? "another game is running" : "no game to run");
    return 0;
  }
  char why[256] = "";
  int ok = 0, crashed = 0;
  if (make_shared(why, sizeof why)) {
    apart.sh = (shared *)(void *)apart.base;
    fill_shared(apart.sh, module_path);
    if (start_process(why, sizeof why)) {
      /* the game's side answers once, without being asked, when it has the game open */
      ok = answered() && apart.sh->answer;
      if (!ok && !apart.lost) {
        snprintf(why, sizeof why, "%.*s", (int)sizeof why - 1, apart.sh->error);
        char how[160];
        collect(how, sizeof how);
      } else if (!ok) {
        /* opening the game here again would crash the launcher the same way */
        crashed = apart.crashed;
        snprintf(why, sizeof why, "%s", crashed ? apart.crash : "the game's process ended as it started");
      }
    }
  }
#if !defined(_WIN32)
  if (shared_fd >= 0) close(shared_fd);
  shared_fd = -1;
#endif
  if (!ok) {
    say_why(error_buf, error_size, why);
    let_go();
    return crashed ? -1 : 0;
  }
  apart.on = 1;
  apart.own = mod->api;
  apart.mod = mod;
  mod->api = &far_api;
  if (mod->draw_list_fn) mod->draw_list_fn = far_draw_list;
  if (mod->set_view_fn) mod->set_view_fn = far_set_view;
  if (mod->extras_supported_fn) mod->extras_supported_fn = far_extras_supported;
  if (mod->rumble_fn) mod->rumble_fn = far_rumble;
  if (mod->state_fn) mod->state_fn = far_state;
  if (mod->state_restored_fn) mod->state_restored_fn = far_state_restored;
  return 1;
}

/* ---- the game's side ---- */

static struct {
  uint8_t *base;
  shared *sh;
  link_ends link;
} here;

/* Tells the launcher what a hook has, in the middle of answering, and waits for it to have been heard. */
static void tell(void) {
  if (!send_byte(&here.link, TOLD) || next_byte(&here.link) != GO_ON) _Exit(0); /* the launcher is gone */
}

static void on_save(const uint8_t *bytes, uint32_t size, void *unused) {
  (void)unused;
  if (size > SAVE_ROOM || !make_room(here.base, SAVE_AT, size)) return;
  if (size && bytes) memcpy(here.base + SAVE_AT, bytes, size);
  here.sh->told_size = (int64_t)size;
  tell();
}

static void on_unlock(const char *id, void *unused) {
  (void)unused;
  snprintf(here.sh->told_id, sizeof here.sh->told_id, "%s", id ? id : "");
  here.sh->told_size = -1;
  tell();
}

static int give_frame(const dp_module_api *api) {
  dp_frame frame;
  memset(&frame, 0, sizeof frame);
  if (!api->draw(&frame) || !frame.pixels || frame.width <= 0 || frame.height <= 0) return 0;
  int stride = frame.stride_pixels > 0 ? frame.stride_pixels : frame.width;
  uint64_t bytes = (uint64_t)stride * (uint64_t)frame.height * 4u;
  if (stride < frame.width || bytes > FRAME_ROOM || !make_room(here.base, FRAME_AT, (size_t)bytes)) return 0;
  memcpy(here.base + FRAME_AT, frame.pixels, (size_t)bytes - (size_t)(stride - frame.width) * 4u);
  here.sh->frame_width = frame.width;
  here.sh->frame_height = frame.height;
  here.sh->frame_stride = stride;
  return 1;
}

static int give_sound(const dp_module_api *api, int count) {
  if (count < 0 || count > SOUND_MOST || !make_room(here.base, SOUND_AT, SOUND_ROOM)) return 0;
  float *made = (float *)(void *)(here.base + SOUND_AT);
  return api->sound_render(made, made + SOUND_MOST, count);
}

/* A list that points at the game's own memory can't be read from outside, so the game's picture is used instead. */
static int give_list(const dp_loaded_module *mod) {
  dp_draw_list_view view;
  memset(&view, 0, sizeof view);
  if (!mod->draw_list_fn || !mod->draw_list_fn(&view) || view.gpu_frame || view.byte_size > LIST_ROOM) return 0;
  if (view.byte_size && (!view.bytes || !make_room(here.base, LIST_AT, view.byte_size))) return 0;
  if (view.byte_size) memcpy(here.base + LIST_AT, view.bytes, view.byte_size);
  here.sh->list = view;
  return 1;
}

/* Copies the game's state out to the shared memory, or back from it once the launcher has written over it. */
static int move_state(const dp_loaded_module *mod, int most, int back) {
  dp_state_part parts[PARTS_MOST];
  if (!mod->state_fn) return 0;
  int count = mod->state_fn(parts, most < PARTS_MOST ? most : PARTS_MOST);
  size_t at = 0u;
  for (int i = 0; i < count; i++) {
    uint64_t size = parts[i].size;
    if (size > STATE_ROOM - at || (back && size != here.sh->part_size[i])) return 0;
    if (!back && !make_room(here.base, STATE_AT + at, (size_t)size)) return 0;
    if (size && back) memcpy(parts[i].bytes, here.base + STATE_AT + at, (size_t)size);
    else if (size) memcpy(here.base + STATE_AT + at, parts[i].bytes, (size_t)size);
    here.sh->part_size[i] = size;
    at += ((size_t)size + PAGE - 1u) / PAGE * PAGE;
    if (at > STATE_ROOM) at = STATE_ROOM;
  }
  return count;
}

static int answer(const dp_loaded_module *mod, int what) {
  const dp_module_api *api = mod->api;
  shared *sh = here.sh;
  const char *first = sh->text[0];
  switch (what) {
    case ASK_SAVE_PATH: return api->set_save_path(first);
    case ASK_SAVE_NOTIFY: api->set_save_notify(sh->number[0] ? on_save : NULL, NULL); return 1;
    case ASK_UNLOCK_NOTIFY: api->set_unlock_notify(sh->number[0] ? on_unlock : NULL, NULL); return 1;
    case ASK_START_POINT: api->set_start_point(first); return 1;
    case ASK_ATTACH: return api->attach_copy(first, sh->text[1]);
    case ASK_ATTACHED: return api->copy_attached(first);
    case ASK_EXTRA_AVAILABLE: return api->extra_available(first);
    case ASK_EXTRA_GET: return api->extra_get(first);
    case ASK_EXTRA_SET: return api->extra_set(first, sh->number[0]);
    case ASK_SOUND_RATE: api->sound_set_rate(sh->number[0], sh->number[1]); return 1;
    case ASK_START: return api->start();
    case ASK_STEP: {
      dp_input input = sh->input;
      return api->step(sh->has_input ? &input : NULL);
    }
    case ASK_DRAW: return give_frame(api);
    case ASK_SOUND: return give_sound(api, sh->number[0]);
    case ASK_CLEAR_ERROR: api->clear_error(); return 1;
    case ASK_VIEW: return mod->set_view_fn ? mod->set_view_fn(sh->number[0], sh->number[1]) : 0;
    case ASK_EXTRAS_SUPPORTED: return mod->extras_supported_fn ? mod->extras_supported_fn() : 0;
    case ASK_RUMBLE: {
      uint8_t small = 0u, large = 0u;
      int has = mod->rumble_fn ? mod->rumble_fn(&small, &large) : 0;
      sh->small_motor = small;
      sh->large_motor = large;
      return has;
    }
    case ASK_LIST: return give_list(mod);
    case ASK_STATE: return move_state(mod, sh->number[0], 0);
    case ASK_STATE_BACK:
      if (move_state(mod, PARTS_MOST, 1) > 0 && mod->state_restored_fn) mod->state_restored_fn();
      return 1;
    default: return 0;
  }
}

/* How the game is, which the launcher reads whenever it likes without asking. */
static void note_how_it_is(const dp_module_api *api) {
  const char *error = api->last_error();
  here.sh->stopped = api->stopped();
  here.sh->has_error = error != NULL;
  if (error) snprintf(here.sh->error, sizeof here.sh->error, "%s", error);
  here.sh->saves_written = api->saves_written();
  here.sh->saves_failed = api->saves_failed();
}

#if defined(_WIN32)

static LONG WINAPI on_fault(EXCEPTION_POINTERS *info) {
  if (here.sh) here.sh->died_of = (uint32_t)info->ExceptionRecord->ExceptionCode;
  (void)TerminateProcess(GetCurrentProcess(), 1u);
  return EXCEPTION_EXECUTE_HANDLER;
}

static void on_abort(int sig) {
  (void)sig;
  if (here.sh) here.sh->died_of = 0xC0000409u; /* what Windows calls a program that ended itself */
  (void)TerminateProcess(GetCurrentProcess(), 1u);
}

/* No window of the system's about a program that crashed: the launcher says so itself. */
static void watch_for_crashes(void) {
  (void)SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  (void)SetUnhandledExceptionFilter(on_fault);
  (void)signal(SIGABRT, on_abort);
}

static int take_shared(int argc, char **argv) {
  if (argc != 5) return 0;
  here.link.in = (HANDLE)(uintptr_t)strtoull(argv[2], NULL, 16);
  here.link.out = (HANDLE)(uintptr_t)strtoull(argv[3], NULL, 16);
  here.base = (uint8_t *)MapViewOfFile((HANDLE)(uintptr_t)strtoull(argv[4], NULL, 16), FILE_MAP_ALL_ACCESS, 0u, 0u, 0u);
  return here.base != NULL && make_room(here.base, 0u, sizeof(shared));
}

#else

/* Notes the signal and ends at once, before the system spends seconds keeping a picture of the crash. A fault the
   game's own runtime catches (kit/c/host-module.c) never comes here: it only stops the game. */
static void on_fault(int sig) {
  if (here.sh) here.sh->died_of = (uint32_t)sig;
  _exit(128 + sig);
}

static void watch_for_crashes(void) {
  static uint8_t spare_stack[64 * 1024];
  stack_t spare;
  memset(&spare, 0, sizeof spare);
  spare.ss_sp = spare_stack;
  spare.ss_size = sizeof spare_stack;
  (void)sigaltstack(&spare, NULL);
  struct sigaction act;
  memset(&act, 0, sizeof act);
  act.sa_handler = on_fault;
  act.sa_flags = SA_ONSTACK;
  sigemptyset(&act.sa_mask);
  const int faults[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP };
  for (size_t i = 0; i < sizeof faults / sizeof faults[0]; i++) (void)sigaction(faults[i], &act, NULL);
  /* what asks both processes to end is the launcher's to answer: the game ends when it is told to, or left alone */
  act.sa_handler = SIG_IGN;
  act.sa_flags = 0;
  const int asked[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGPIPE };
  for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) (void)sigaction(asked[i], &act, NULL);
#if defined(__linux__)
  /* and a game that never answers again doesn't run on after a launcher that was killed */
  (void)prctl(PR_SET_NAME, "dreamports-game");
  (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
  if ((int32_t)getppid() != here.sh->launcher_pid) _exit(0);
#endif
}

static int take_shared(int argc, char **argv) {
  (void)argv;
  struct stat st;
  if (argc != 2 || fstat(GAME_MEMORY_FD, &st) != 0 || (uint64_t)st.st_size < (uint64_t)SHARED_SIZE) return 0;
  void *base = mmap(NULL, SHARED_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, GAME_MEMORY_FD, 0);
  if (base == MAP_FAILED) return 0;
  close(GAME_MEMORY_FD);
  here.base = (uint8_t *)base;
  here.link.fd = GAME_LINK_FD;
  (void)fcntl(GAME_LINK_FD, F_SETFD, FD_CLOEXEC);
  return 1;
}

#endif

int dp_apart_main(int argc, char **argv) {
  if (argc < 2 || !argv || !argv[1] || strcmp(argv[1], APART_ARG) != 0) return -1;
  if (!take_shared(argc, argv)) {
    fprintf(stderr, "%s is only for the launcher's own use\n", APART_ARG);
    return 2;
  }
  shared *sh = here.sh = (shared *)(void *)here.base;
  watch_for_crashes();

  dp_loaded_module mod;
  memset(&mod, 0, sizeof mod);
  sh->error[0] = '\0';
  if (sh->magic != APART_MAGIC || sh->size != (uint32_t)sizeof *sh || sh->shared_mb != (uint32_t)(SHARED_SIZE / MB) ||
      sh->abi != DP_MODULE_ABI_VERSION) {
    /* a launcher replaced by a newer one while it runs: the two don't agree on where things are */
    return 2;
  }
  dp_verify_policy policy;
  dp_verify_policy_default(&policy);
  policy.allow_unsigned = sh->allow_unsigned;
  memcpy(policy.pubkey, sh->pubkey, sizeof policy.pubkey);
  sh->answer = dp_loader_open_with_policy(sh->module_path, &policy, &mod, sh->error, sizeof sh->error);
  if (!sh->answer) {
    (void)send_byte(&here.link, DONE);
    return 1;
  }
  note_how_it_is(mod.api);
  if (!send_byte(&here.link, DONE)) return 0;

  for (;;) {
    int what = next_byte(&here.link);
    if (what < 0) break;
    if (what == ASK_SHUTDOWN) {
      sh->saves_written = mod.api->saves_written();
      dp_loader_close(&mod);
      (void)fflush(NULL);
      (void)send_byte(&here.link, DONE);
      return 0;
    }
    sh->answer = answer(&mod, what);
    note_how_it_is(mod.api);
    if (!send_byte(&here.link, DONE)) break;
  }
  /* the launcher is gone: the last save still reaches its file */
  mod.api->set_save_notify(NULL, NULL);
  mod.api->set_unlock_notify(NULL, NULL);
  dp_loader_close(&mod);
  return 0;
}

#endif
