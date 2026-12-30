/*
 * Dynamic shared-library loader for Dreamports game modules.
 * Verifies Ed25519 signature before calling dlopen / LoadLibrary unless
 * explicitly allowed by a developer policy.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_LOADER_H
#define DREAMPORTS_LAUNCHER_LOADER_H

#include <stddef.h>
#include <stdint.h>
#include "module.h"
#include "verify.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Handle to a validated, loaded Dreamports game module. */
typedef struct dp_loaded_module {
  void *handle;
  const dp_module_api *api;
  dp_module_assets_fn assets_fn;
  dp_module_draw_list_fn draw_list_fn;
  dp_module_set_view_fn set_view_fn;
  dp_module_extras_supported_fn extras_supported_fn;
  dp_module_rumble_fn rumble_fn;
  dp_module_state_fn state_fn;
  dp_module_state_restored_fn state_restored_fn;
  uint32_t module_abi_version;
} dp_loaded_module;

/**
 * Verifies the module signature per `policy` BEFORE opening the library, then
 * checks DP_MODULE_SYMBOL, DP_MODULE_ABI_VERSION, api->struct_size, and callbacks.
 */
int dp_loader_open_with_policy(
  const char *path,
  const dp_verify_policy *policy,
  dp_loaded_module *out,
  char *error_buf,
  size_t error_size
);

/**
 * Opens the game module at `path` enforcing the process-wide `dp_verify_global_policy()`.
 */
int dp_loader_open(const char *path, dp_loaded_module *out, char *error_buf, size_t error_size);

/** Calls api->shutdown() (if present), closes the shared library, and zeroes `mod`. */
void dp_loader_close(dp_loaded_module *mod);

#ifdef __cplusplus
}
#endif

#endif
