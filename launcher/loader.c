/*
 * Cross-platform dynamic loader with strict ABI version validation.
 *
 * SPDX-License-Identifier: MIT
 */

#include "loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x00000100u
#endif
#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800u
#endif

static HMODULE load_library_safe_win32(const char *path) {
  int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
  if (wlen <= 0) return NULL;
  WCHAR *wpath = (WCHAR *)malloc((size_t)wlen * sizeof(WCHAR));
  if (!wpath) return NULL;
  HMODULE dll = NULL;
  if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wlen) > 0) {
    DWORD need = GetFullPathNameW(wpath, 0u, NULL, NULL);
    if (need > 0u) {
      WCHAR *wfull = (WCHAR *)malloc((size_t)need * sizeof(WCHAR));
      if (wfull) {
        DWORD flen = GetFullPathNameW(wpath, need, wfull, NULL);
        if (flen > 0u && flen < need) {
          dll = LoadLibraryExW(wfull, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        free(wfull);
      }
    }
  }
  free(wpath);
  return dll;
}
#else
#include <dlfcn.h>
#endif

static void set_error(char *buf, size_t size, const char *text) {
  if (!buf || !size) return;
  snprintf(buf, size, "%s", text ? text : "unknown error");
}

static void close_handle(void *handle) {
  if (!handle) return;
#if defined(_WIN32)
  FreeLibrary((HMODULE)handle);
#else
  dlclose(handle);
#endif
}

static int valid_api(const dp_module_api *api) {
  return api->info && api->set_save_path && api->set_save_notify &&
    api->set_unlock_notify && api->saves_written && api->saves_failed &&
    api->set_start_point && api->attach_copy && api->copy_attached &&
    api->extra_available && api->extra_get && api->extra_set &&
    api->sound_set_rate && api->start && api->step && api->draw &&
    api->sound_render && api->stopped && api->last_error &&
    api->clear_error && api->shutdown;
}

int dp_loader_open_with_policy(
  const char *path,
  const dp_verify_policy *policy,
  dp_loaded_module *out,
  char *error_buf,
  size_t error_size
) {
  if (!out || !path || !path[0]) {
    set_error(error_buf, error_size, "module path is required");
    return 0;
  }
  memset(out, 0, sizeof *out);

  const dp_verify_policy *pol = policy ? policy : dp_verify_global_policy();
  if (!pol->allow_unsigned) {
    if (!dp_verify_module_file(path, NULL, pol, error_buf, error_size)) {
      return 0;
    }
  }

  void *handle = NULL;
  dp_module_describe_fn describe = NULL;
#if defined(_WIN32)
  HMODULE dll = load_library_safe_win32(path);
  if (!dll) {
    if (error_buf && error_size) {
      snprintf(error_buf, error_size, "can't open module %s (Windows error %lu)", path, (unsigned long)GetLastError());
    }
    return 0;
  }
  handle = (void *)dll;
  FARPROC sym = GetProcAddress(dll, DP_MODULE_SYMBOL);
  if (sym) memcpy(&describe, &sym, sizeof describe);
#else
  handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    const char *why = dlerror();
    if (error_buf && error_size) snprintf(error_buf, error_size, "can't open module %s: %s", path, why ? why : "dlopen failed");
    return 0;
  }
  void *sym = dlsym(handle, DP_MODULE_SYMBOL);
  if (sym) memcpy(&describe, &sym, sizeof describe);
#endif

  if (!describe) {
    close_handle(handle);
    if (error_buf && error_size) snprintf(error_buf, error_size, "module %s does not export %s", path, DP_MODULE_SYMBOL);
    return 0;
  }

  uint32_t module_abi = 0;
  const dp_module_api *api = NULL;
  int ok = describe(DP_MODULE_ABI_VERSION, &module_abi, &api);
  if (!ok || module_abi != DP_MODULE_ABI_VERSION) {
    close_handle(handle);
    if (error_buf && error_size) {
      snprintf(
        error_buf, error_size,
        "incompatible module ABI for %s: launcher expects version %u, module reported version %u",
        path, (unsigned)DP_MODULE_ABI_VERSION, (unsigned)module_abi
      );
    }
    return 0;
  }

  if (!api || api->abi_version != DP_MODULE_ABI_VERSION || api->struct_size != sizeof(dp_module_api) || !valid_api(api)) {
    uint32_t table_abi = api ? api->abi_version : 0u;
    uint32_t table_size = api ? api->struct_size : 0u;
    close_handle(handle);
    if (error_buf && error_size) {
      snprintf(
        error_buf, error_size,
        "invalid API table from %s (table ABI %u, size %u; expected ABI %u, size %u)",
        path, (unsigned)table_abi, (unsigned)table_size, (unsigned)DP_MODULE_ABI_VERSION, (unsigned)sizeof(dp_module_api)
      );
    }
    return 0;
  }

  out->handle = handle;
  out->api = api;
  out->module_abi_version = module_abi;
  {
    dp_module_assets_fn assets_fn = NULL;
    dp_module_draw_list_fn draw_list_fn = NULL;
    dp_module_set_view_fn set_view_fn = NULL;
    dp_module_extras_supported_fn extras_supported_fn = NULL;
    dp_module_rumble_fn rumble_fn = NULL;
    dp_module_state_fn state_fn = NULL;
    dp_module_state_restored_fn state_restored_fn = NULL;
#if defined(_WIN32)
    FARPROC asym = GetProcAddress((HMODULE)handle, DP_MODULE_ASSETS_SYMBOL);
    if (asym) memcpy(&assets_fn, &asym, sizeof assets_fn);
    FARPROC dsym = GetProcAddress((HMODULE)handle, DP_MODULE_DRAW_LIST_SYMBOL);
    if (dsym) memcpy(&draw_list_fn, &dsym, sizeof draw_list_fn);
    FARPROC vsym = GetProcAddress((HMODULE)handle, DP_MODULE_SET_VIEW_SYMBOL);
    if (vsym) memcpy(&set_view_fn, &vsym, sizeof set_view_fn);
    FARPROC esym = GetProcAddress((HMODULE)handle, DP_MODULE_EXTRAS_SUPPORT_SYMBOL);
    if (esym) memcpy(&extras_supported_fn, &esym, sizeof extras_supported_fn);
    FARPROC msym = GetProcAddress((HMODULE)handle, DP_MODULE_RUMBLE_SYMBOL);
    if (msym) memcpy(&rumble_fn, &msym, sizeof rumble_fn);
    FARPROC ssym = GetProcAddress((HMODULE)handle, DP_MODULE_STATE_SYMBOL);
    if (ssym) memcpy(&state_fn, &ssym, sizeof state_fn);
    FARPROC rsym = GetProcAddress((HMODULE)handle, DP_MODULE_STATE_RESTORED_SYMBOL);
    if (rsym) memcpy(&state_restored_fn, &rsym, sizeof state_restored_fn);
#else
    void *asym = dlsym(handle, DP_MODULE_ASSETS_SYMBOL);
    if (asym) memcpy(&assets_fn, &asym, sizeof assets_fn);
    void *dsym = dlsym(handle, DP_MODULE_DRAW_LIST_SYMBOL);
    if (dsym) memcpy(&draw_list_fn, &dsym, sizeof draw_list_fn);
    void *vsym = dlsym(handle, DP_MODULE_SET_VIEW_SYMBOL);
    if (vsym) memcpy(&set_view_fn, &vsym, sizeof set_view_fn);
    void *esym = dlsym(handle, DP_MODULE_EXTRAS_SUPPORT_SYMBOL);
    if (esym) memcpy(&extras_supported_fn, &esym, sizeof extras_supported_fn);
    void *msym = dlsym(handle, DP_MODULE_RUMBLE_SYMBOL);
    if (msym) memcpy(&rumble_fn, &msym, sizeof rumble_fn);
    void *ssym = dlsym(handle, DP_MODULE_STATE_SYMBOL);
    if (ssym) memcpy(&state_fn, &ssym, sizeof state_fn);
    void *rsym = dlsym(handle, DP_MODULE_STATE_RESTORED_SYMBOL);
    if (rsym) memcpy(&state_restored_fn, &rsym, sizeof state_restored_fn);
#endif
    out->assets_fn = assets_fn;
    out->draw_list_fn = draw_list_fn;
    out->set_view_fn = set_view_fn;
    out->extras_supported_fn = extras_supported_fn;
    out->rumble_fn = rumble_fn;
    /* a module with only one of the two can't be put back, so it has neither */
    out->state_fn = (state_fn && state_restored_fn) ? state_fn : NULL;
    out->state_restored_fn = (state_fn && state_restored_fn) ? state_restored_fn : NULL;
  }
  return 1;
}

int dp_loader_open(const char *path, dp_loaded_module *out, char *error_buf, size_t error_size) {
  return dp_loader_open_with_policy(path, dp_verify_global_policy(), out, error_buf, error_size);
}

void dp_loader_close(dp_loaded_module *mod) {
  if (!mod) return;
  if (mod->api && mod->api->shutdown) mod->api->shutdown();
  close_handle(mod->handle);
  memset(mod, 0, sizeof *mod);
}
