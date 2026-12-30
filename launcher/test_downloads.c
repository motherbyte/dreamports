/*
 * Unit and security tests for FIPS 180-4 SHA-512, RFC 8032 Ed25519
 * verification, module/manifest signature checks, filename/game_id
 * validation, redirect policy checks, and Get Games UI rendering.
 * Pure C11, MIT licensed, zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "downloads.h"
#include "downloads_ui.h"
#include "ed25519.h"
#include "net.h"
#include "verify.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define CHECK(cond, msg) do { \
  if (!(cond)) { \
    fprintf(stderr, "FAIL (%s:%d): %s\n", __FILE__, __LINE__, (msg)); \
    return 1; \
  } \
} while (0)

static int read_all(const char *path, uint8_t **out_buf, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long sz = ftell(f);
  if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t got = sz > 0 ? fread(buf, 1u, (size_t)sz, f) : 0u;
  fclose(f);
  if (got != (size_t)sz) {
    free(buf);
    return 0;
  }
  buf[sz] = 0;
  *out_buf = buf;
  *out_len = (size_t)sz;
  return 1;
}

static int test_sha512_vectors(void) {
  uint8_t digest[64];
  char hex[129];

  dp_sha512("", 0u, digest);
  dp_ed25519_bytes_to_hex(digest, 64u, hex);
  CHECK(strcmp(hex,
    "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
    "47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e") == 0,
    "SHA-512 empty string NIST vector");

  dp_sha512("abc", 3u, digest);
  dp_ed25519_bytes_to_hex(digest, 64u, hex);
  CHECK(strcmp(hex,
    "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
    "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f") == 0,
    "SHA-512 'abc' NIST vector");

  dp_sha512_ctx ctx;
  dp_sha512_init(&ctx);
  dp_sha512_update(&ctx, "a", 1u);
  dp_sha512_update(&ctx, "b", 1u);
  dp_sha512_update(&ctx, "c", 1u);
  dp_sha512_final(&ctx, digest);
  dp_ed25519_bytes_to_hex(digest, 64u, hex);
  CHECK(strcmp(hex,
    "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
    "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f") == 0,
    "SHA-512 streaming update vector");
  return 0;
}

static int test_rfc8032_ed25519(void) {
  /* Vector 1: empty message */
  uint8_t pk[32];
  uint8_t sig[64];
  CHECK(dp_ed25519_hex_to_bytes(
    "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", pk, 32u), "v1 pk hex");
  CHECK(dp_ed25519_hex_to_bytes(
    "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
    "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", sig, 64u), "v1 sig hex");
  CHECK(dp_ed25519_verify(sig, "", 0u, pk) == 1, "RFC 8032 vector 1 valid");

  /* Vector 2: single byte 0x72 */
  static const uint8_t m2[1] = { 0x72u };
  CHECK(dp_ed25519_hex_to_bytes(
    "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", pk, 32u), "v2 pk hex");
  CHECK(dp_ed25519_hex_to_bytes(
    "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
    "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00", sig, 64u), "v2 sig hex");
  CHECK(dp_ed25519_verify(sig, m2, 1u, pk) == 1, "RFC 8032 vector 2 valid");

  /* Vector 3: two bytes 0xaf 0x82 */
  static const uint8_t m3[2] = { 0xafu, 0x82u };
  CHECK(dp_ed25519_hex_to_bytes(
    "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", pk, 32u), "v3 pk hex");
  CHECK(dp_ed25519_hex_to_bytes(
    "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
    "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a", sig, 64u), "v3 sig hex");
  CHECK(dp_ed25519_verify(sig, m3, 2u, pk) == 1, "RFC 8032 vector 3 valid");

  /* 1-bit flips in msg, sig, pk must all fail cleanly */
  uint8_t bad_m3[2] = { 0xaeu, 0x82u };
  CHECK(dp_ed25519_verify(sig, bad_m3, 2u, pk) == 0, "reject 1-bit msg flip");

  uint8_t bad_sig[64];
  memcpy(bad_sig, sig, 64u);
  bad_sig[0] ^= 0x01u;
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject 1-bit R flip");

  memcpy(bad_sig, sig, 64u);
  bad_sig[63] ^= 0x01u;
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject 1-bit S flip");

  uint8_t bad_pk[32];
  memcpy(bad_pk, pk, 32u);
  bad_pk[15] ^= 0x04u;
  CHECK(dp_ed25519_verify(sig, m3, 2u, bad_pk) == 0, "reject 1-bit pk flip");

  /* Non-canonical S >= L (set S = L and S = L + 1) */
  uint8_t l_le[32];
  CHECK(dp_ed25519_hex_to_bytes(
    "edd3f55c1a631258d69cf7a2def9de1400000000000000000000000000000010", l_le, 32u), "L hex");
  memcpy(bad_sig, sig, 64u);
  memcpy(bad_sig + 32, l_le, 32u);
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject S == L");
  bad_sig[32] += 1u;
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject S == L + 1");

  /* Non-canonical y >= p (y = p) in R and A */
  uint8_t p_le[32];
  CHECK(dp_ed25519_hex_to_bytes(
    "edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", p_le, 32u), "p hex");
  memcpy(bad_sig, sig, 64u);
  memcpy(bad_sig, p_le, 32u);
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject non-canonical R y == p");
  CHECK(dp_ed25519_verify(sig, m3, 2u, p_le) == 0, "reject non-canonical A y == p");

  /* x == 0 with sign bit 1: (0, 1) with sign=1 is non-canonical encoding */
  uint8_t x0_neg[32];
  memset(x0_neg, 0, sizeof x0_neg);
  x0_neg[0] = 0x01u;
  x0_neg[31] = 0x80u;
  memcpy(bad_sig, sig, 64u);
  memcpy(bad_sig, x0_neg, 32u);
  CHECK(dp_ed25519_verify(bad_sig, m3, 2u, pk) == 0, "reject x == 0 with negative sign in R");
  CHECK(dp_ed25519_verify(sig, m3, 2u, x0_neg) == 0, "reject x == 0 with negative sign in A");

  /* Small-order torsion public keys (8 * A == identity) */
  uint8_t identity_pk[32];
  memset(identity_pk, 0, sizeof identity_pk);
  identity_pk[0] = 0x01u;
  CHECK(dp_ed25519_verify(sig, m3, 2u, identity_pk) == 0, "reject identity public key");

  uint8_t order2_pk[32];
  CHECK(dp_ed25519_hex_to_bytes(
    "ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", order2_pk, 32u), "order-2 hex");
  CHECK(dp_ed25519_verify(sig, m3, 2u, order2_pk) == 0, "reject order-2 torsion public key");

  uint8_t zero_y_pk[32];
  memset(zero_y_pk, 0, sizeof zero_y_pk);
  CHECK(dp_ed25519_verify(sig, m3, 2u, zero_y_pk) == 0, "reject order-4 y==0 torsion public key");

  return 0;
}

static int test_validation_and_redirects(void) {
  CHECK(dp_downloads_valid_game_id("sonic-advance") == 1, "valid game_id");
  CHECK(dp_downloads_valid_game_id("super-mario-64") == 1, "valid game_id with digits");
  CHECK(dp_downloads_valid_game_id("") == 0, "reject empty game_id");
  CHECK(dp_downloads_valid_game_id("../evil") == 0, "reject traversal game_id");
  CHECK(dp_downloads_valid_game_id("Sonic-Advance") == 0, "reject uppercase game_id");
  CHECK(dp_downloads_valid_game_id("-bad") == 0, "reject leading dash game_id");

  CHECK(dp_downloads_valid_filename("sonic-advance.so") == 1, "valid .so filename");
  CHECK(dp_downloads_valid_filename("sonic-advance.dylib") == 1, "valid .dylib filename");
  CHECK(dp_downloads_valid_filename("sonic-advance.dll") == 1, "valid .dll filename");
  CHECK(dp_downloads_valid_filename("../evil.so") == 0, "reject .. filename");
  CHECK(dp_downloads_valid_filename("a/b.so") == 0, "reject slash filename");
  CHECK(dp_downloads_valid_filename("a\\b.dll") == 0, "reject backslash filename");
  CHECK(dp_downloads_valid_filename("bad.exe") == 0, "reject .exe filename");
  CHECK(dp_downloads_valid_filename("Bad.so") == 0, "reject uppercase filename");
  CHECK(dp_downloads_valid_filename("") == 0, "reject empty filename");

  CHECK(dp_downloads_valid_version("0.1.0") == 1, "valid semver");
  CHECK(dp_downloads_valid_version("1.2.3-rc1") == 1, "valid semver prerelease");
  CHECK(dp_downloads_valid_version("2.0.0+build5") == 1, "valid semver build metadata");
  CHECK(dp_downloads_valid_version("") == 0, "reject empty version");
  CHECK(dp_downloads_valid_version("0.1") == 0, "reject two-part version");
  CHECK(dp_downloads_valid_version("v0.1.0") == 0, "reject leading v in version");
  CHECK(dp_downloads_valid_version("0.1.0-") == 0, "reject trailing dash in version");

  CHECK(dp_downloads_compare_versions("0.2.0", "0.1.0") > 0, "0.2.0 > 0.1.0");
  CHECK(dp_downloads_compare_versions("0.1.10", "0.1.2") > 0, "0.1.10 > 0.1.2");
  CHECK(dp_downloads_compare_versions("1.0.0", "1.0.0-rc1") > 0, "release > prerelease");
  CHECK(dp_downloads_compare_versions("1.0.0-rc2", "1.0.0-rc1") > 0, "rc2 > rc1");
  CHECK(dp_downloads_compare_versions("0.1.0", "0.1.0+abc") == 0, "build metadata ignored in comparison");
  CHECK(dp_downloads_compare_versions("0.0.9", "0.1.0") < 0, "0.0.9 < 0.1.0");

  CHECK(dp_downloads_valid_launcher_filename("dreamports-launcher") == 1, "valid linux launcher filename");
  CHECK(dp_downloads_valid_launcher_filename("Dreamports-linux-x64.AppImage") == 1, "valid AppImage filename");
  CHECK(dp_downloads_valid_launcher_filename("dreamports-launcher.exe") == 1, "valid windows exe filename");
  CHECK(dp_downloads_valid_launcher_filename("") == 0, "reject empty launcher filename");
  CHECK(dp_downloads_valid_launcher_filename("../evil") == 0, "reject .. in launcher filename");
  CHECK(dp_downloads_valid_launcher_filename("a/b") == 0, "reject slash in launcher filename");
  CHECK(dp_downloads_valid_launcher_filename("bad.so") == 0, "reject .so launcher filename");
  CHECK(dp_downloads_valid_launcher_filename("BAD.DLL") == 0, "reject .DLL launcher filename");

  char orig[256];
  char path[512];
  char err[256];

  /* Allowed: HTTPS -> HTTPS CDN redirect */
  CHECK(dp_net_resolve_redirect(
    "https://github.com", "/motherbyte/dreamports/releases/download/v1/game.so",
    "https://objects.githubusercontent.com/github-production-release-asset/123?token=abc",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 1, "allow HTTPS CDN redirect");
  CHECK(strcmp(orig, "https://objects.githubusercontent.com") == 0, "normalized CDN origin");

  /* Allowed: loopback HTTP -> relative CDN path */
  CHECK(dp_net_resolve_redirect(
    "http://127.0.0.1:8080", "/releases/latest/download/game.so",
    "/cdn/assets/game.so",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 1, "allow relative loopback redirect");
  CHECK(strcmp(orig, "http://127.0.0.1:8080") == 0, "kept loopback origin");
  CHECK(strcmp(path, "/cdn/assets/game.so") == 0, "resolved relative path");

  /* Refused: HTTPS -> HTTP downgrade on same host */
  CHECK(dp_net_resolve_redirect(
    "https://dreamports.net", "/releases/manifest.json",
    "http://dreamports.net/releases/manifest.json",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 0, "refuse HTTPS->HTTP downgrade");

  /* Refused: HTTPS -> loopback HTTP downgrade */
  CHECK(dp_net_resolve_redirect(
    "https://dreamports.net", "/releases/manifest.json",
    "http://127.0.0.1/releases/manifest.json",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 0, "refuse HTTPS->loopback HTTP downgrade");

  /* Refused: loopback HTTP -> remote non-loopback HTTP */
  CHECK(dp_net_resolve_redirect(
    "http://127.0.0.1:8080", "/a",
    "http://evil.example/b",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 0, "refuse remote HTTP redirect");

  /* Refused: ftp scheme */
  CHECK(dp_net_resolve_redirect(
    "https://dreamports.net", "/a",
    "ftp://dreamports.net/b",
    orig, sizeof orig, path, sizeof path, err, sizeof err) == 0, "refuse ftp:// redirect");

  return 0;
}

static int test_manifest_freshness(void) {
  dp_download_list *a = (dp_download_list *)calloc(1u, sizeof *a);
  dp_download_list *b = (dp_download_list *)calloc(1u, sizeof *b);
  CHECK(a != NULL && b != NULL, "alloc manifest comparison structs");

  /* Higher serial wins even if timestamp is older */
  a->manifest_serial = 2u;
  snprintf(a->generated_at, sizeof a->generated_at, "2026-12-01T00:00:00Z");
  b->manifest_serial = 1u;
  snprintf(b->generated_at, sizeof b->generated_at, "2026-12-12T23:59:59Z");
  CHECK(dp_downloads_compare_manifests(a, b) > 0, "serial 2 > serial 1");
  CHECK(dp_downloads_compare_manifests(b, a) < 0, "serial 1 < serial 2");

  /* Equal serial falls back to generated_at */
  b->manifest_serial = 2u;
  CHECK(dp_downloads_compare_manifests(a, b) < 0, "equal serial compares generated_at");

  /* Non-zero serial wins over missing serial */
  b->manifest_serial = 0u;
  CHECK(dp_downloads_compare_manifests(a, b) > 0, "present serial beats absent serial");

  /* Both missing serial compares UTC timestamps (including fractional ms) */
  a->manifest_serial = 0u;
  snprintf(a->generated_at, sizeof a->generated_at, "2026-12-12T10:00:00.500Z");
  snprintf(b->generated_at, sizeof b->generated_at, "2026-12-12T10:00:00.100Z");
  CHECK(dp_downloads_compare_manifests(a, b) > 0, "later fractional ms timestamp wins");

  /* Equal timestamps tie */
  snprintf(b->generated_at, sizeof b->generated_at, "2026-12-12T10:00:00.500Z");
  CHECK(dp_downloads_compare_manifests(a, b) == 0, "identical serial/timestamp ties");

  /* Valid timestamp beats invalid/empty timestamp */
  snprintf(b->generated_at, sizeof b->generated_at, "not-a-timestamp");
  CHECK(dp_downloads_compare_manifests(a, b) > 0, "valid timestamp beats malformed timestamp");

  free(a);
  free(b);
  return 0;
}

typedef struct dl_prog_probe {
  int calls;
  uint64_t last_done;
} dl_prog_probe;

static void record_dl_progress(uint64_t done, uint64_t total, const char *phase, void *ud) {
  (void)total;
  (void)phase;
  dl_prog_probe *p = (dl_prog_probe *)ud;
  if (!p) return;
  p->calls++;
  p->last_done = done;
}

static int test_signed_artifacts(
  const char *pubkey_hex,
  const char *mod_path,
  const char *manifest_path,
  const char *manifest_sig_path,
  const char *work_dir,
  const char *launcher_path_opt,
  const char *launcher_ver_opt
) {
  dp_verify_policy pol;
  dp_verify_policy_default(&pol);
  CHECK(pol.allow_unsigned == 0, "default policy forbids unsigned");
  CHECK(dp_verify_policy_set_hex_pubkey(&pol, pubkey_hex, NULL, 0u) == 1, "set hex pubkey");
  CHECK(dp_verify_policy_set_hex_pubkey(&pol, "zzzz", NULL, 0u) == 0, "reject bad hex pubkey");

  char err[256];
  CHECK(dp_verify_module_file(mod_path, NULL, &pol, err, sizeof err) == 1, "verify signed module");

  /* Wrong pubkey fails */
  dp_verify_policy wrong_pol;
  dp_verify_policy_default(&wrong_pol);
  wrong_pol.pubkey[0] ^= 0x55u;
  CHECK(dp_verify_module_file(mod_path, NULL, &wrong_pol, err, sizeof err) == 0, "reject wrong pubkey");

  /* Wrong target triple fails */
  dp_verify_policy wrong_target = pol;
  wrong_target.target_triple = "plan9-mips";
  CHECK(dp_verify_module_file(mod_path, NULL, &wrong_target, err, sizeof err) == 0, "reject wrong target triple");

  /* Missing .sig fails */
  CHECK(dp_verify_module_file(mod_path, "/nonexistent-missing.sig", &pol, err, sizeof err) == 0, "reject missing .sig");

  /* Copy module to a renamed path and tamper 1 byte */
  uint8_t *mod_bytes = NULL;
  size_t mod_len = 0u;
  CHECK(read_all(mod_path, &mod_bytes, &mod_len) && mod_len > 4u, "read signed module");

  char orig_sig_path[512];
  snprintf(orig_sig_path, sizeof orig_sig_path, "%s.sig", mod_path);

  char renamed_path[512];
  snprintf(renamed_path, sizeof renamed_path, "%s/renamed.so", work_dir);
  FILE *rf = fopen(renamed_path, "wb");
  CHECK(rf != NULL, "create renamed file");
  CHECK(fwrite(mod_bytes, 1u, mod_len, rf) == mod_len, "write renamed bytes");
  fclose(rf);
  CHECK(dp_verify_module_file(renamed_path, orig_sig_path, &pol, err, sizeof err) == 0, "reject renamed module");

  const char *slash = strrchr(mod_path, '/');
#ifdef _WIN32
  const char *bslash = strrchr(mod_path, '\\');
  if (bslash && (!slash || bslash > slash)) slash = bslash;
#endif
  const char *base = slash ? slash + 1 : mod_path;
  char tampered_path[512];
  snprintf(tampered_path, sizeof tampered_path, "%s/%s", work_dir, base);
  mod_bytes[mod_len / 2u] ^= 0x01u;
  FILE *tf = fopen(tampered_path, "wb");
  CHECK(tf != NULL, "create tampered file");
  CHECK(fwrite(mod_bytes, 1u, mod_len, tf) == mod_len, "write tampered bytes");
  fclose(tf);
  CHECK(dp_verify_module_file(tampered_path, orig_sig_path, &pol, err, sizeof err) == 0,
    "reject 1-byte tampered module");
  uint8_t *man = NULL;
  uint8_t *msig = NULL;
  size_t man_len = 0u;
  size_t msig_len = 0u;
  CHECK(read_all(manifest_path, &man, &man_len), "read manifest");
  CHECK(read_all(manifest_sig_path, &msig, &msig_len), "read manifest sig");
  CHECK(dp_verify_manifest_bytes(man, man_len, msig, msig_len, &pol, err, sizeof err) == 1, "verify signed manifest");
  man[0] ^= 0x02u;
  CHECK(dp_verify_manifest_bytes(man, man_len, msig, msig_len, &pol, err, sizeof err) == 0, "reject tampered manifest");

  if (launcher_path_opt && launcher_ver_opt) {
    CHECK(dp_verify_launcher_file(launcher_path_opt, NULL, launcher_ver_opt, NULL, &pol, err, sizeof err) == 1,
          "verify signed launcher binary");
    CHECK(dp_verify_launcher_file(launcher_path_opt, NULL, "9.9.9", NULL, &pol, err, sizeof err) == 0,
          "reject launcher binary with wrong version");
    CHECK(dp_verify_launcher_file(launcher_path_opt, NULL, launcher_ver_opt, NULL, &wrong_target, err, sizeof err) == 0,
          "reject launcher binary with wrong target triple");
    CHECK(dp_verify_launcher_file(launcher_path_opt, NULL, launcher_ver_opt, NULL, &wrong_pol, err, sizeof err) == 0,
          "reject launcher binary with wrong pubkey");
    CHECK(dp_verify_launcher_file(launcher_path_opt, NULL, launcher_ver_opt, "other-bin", &pol, err, sizeof err) == 0,
          "reject launcher binary with mismatched filename");
    CHECK(dp_verify_launcher_file(mod_path, NULL, launcher_ver_opt, NULL, &pol, err, sizeof err) == 0,
          "reject cross-domain module signature checked as launcher");
    CHECK(dp_verify_module_file(launcher_path_opt, NULL, &pol, err, sizeof err) == 0,
          "reject cross-domain launcher signature checked as module");

    uint8_t *l_bytes = NULL;
    size_t l_len = 0u;
    CHECK(read_all(launcher_path_opt, &l_bytes, &l_len) && l_len > 4u, "read signed launcher");
    const char *ls1 = strrchr(launcher_path_opt, '/');
#ifdef _WIN32
    const char *ls2 = strrchr(launcher_path_opt, '\\');
    if (ls2 && (!ls1 || ls2 > ls1)) ls1 = ls2;
#endif
    const char *lbase = ls1 ? ls1 + 1 : launcher_path_opt;
    char lsig_path[512];
    snprintf(lsig_path, sizeof lsig_path, "%s.sig", launcher_path_opt);
    char ltampered[512];
    snprintf(ltampered, sizeof ltampered, "%s/%s.tampered", work_dir, lbase);
    l_bytes[l_len / 2u] ^= 0x01u;
    FILE *ltf = fopen(ltampered, "wb");
    CHECK(ltf != NULL, "create tampered launcher");
    CHECK(fwrite(l_bytes, 1u, l_len, ltf) == l_len, "write tampered launcher");
    fclose(ltf);
    CHECK(dp_verify_launcher_file(ltampered, lsig_path, launcher_ver_opt, lbase, &pol, err, sizeof err) == 0,
          "reject 1-byte tampered launcher binary");
    remove(ltampered);
    free(l_bytes);
  }

  /* Test local release folder fetch_ex, configured_source, cancel, progress, unique staging, and paired swap. */
  const char *mslash = strrchr(manifest_path, '/');
#ifdef _WIN32
  const char *mbslash = strrchr(manifest_path, '\\');
  if (mbslash && (!mslash || mbslash > mslash)) mslash = mbslash;
#endif
  if (mslash && (size_t)(mslash - manifest_path) < 512u) {
    char rel_dir[512];
    size_t rlen = (size_t)(mslash - manifest_path);
    memcpy(rel_dir, manifest_path, rlen);
    rel_dir[rlen] = '\0';

    dp_download_list *dlist = (dp_download_list *)calloc(1u, sizeof *dlist);
    CHECK(dlist != NULL, "alloc dlist");
    volatile int cancel_yes = 1;
    volatile int cancel_no = 0;
    CHECK(dp_downloads_fetch_manifest_ex(rel_dir, &pol, dlist, &cancel_yes, NULL, NULL, err, sizeof err) == 0,
          "pre-canceled fetch_manifest_ex fails cleanly");
    CHECK(dp_downloads_fetch_manifest_ex(rel_dir, &pol, dlist, &cancel_no, NULL, NULL, err, sizeof err) == 1,
          "fetch_manifest_ex from local folder");
    CHECK(strcmp(dlist->configured_source, rel_dir) == 0, "configured_source stores original source string");
    if (dlist->count > 0u) {
      char inst_dir[512];
      char inst_path[768];
      snprintf(inst_dir, sizeof inst_dir, "%s/inst_check", work_dir);
      snprintf(inst_path, sizeof inst_path, "%s/%s", inst_dir, dlist->items[0].filename);
      CHECK(dp_downloads_install_game_ex(&dlist->items[0], inst_dir, &pol, &cancel_yes, NULL, NULL,
                                         err, sizeof err) == 0,
            "pre-canceled install_game_ex aborts cleanly");
      dl_prog_probe dpp;
      memset(&dpp, 0, sizeof dpp);
      CHECK(dp_downloads_install_game_ex(&dlist->items[0], inst_dir, &pol, &cancel_no,
                                         record_dl_progress, &dpp,
                                         err, sizeof err) == 1,
            "install_game_ex installs verified module");
      CHECK(dpp.calls > 0 && dpp.last_done > 0u, "install_game_ex reports progress");
      CHECK(dp_verify_module_file(inst_path, NULL, &pol, err, sizeof err) == 1,
            "installed module + .sig verify cleanly");
      /* Re-install over existing binary + .sig exercises paired backup & atomic swap. */
      CHECK(dp_downloads_install_game_ex(&dlist->items[0], inst_dir, &pol, &cancel_no,
                                         record_dl_progress, &dpp,
                                         err, sizeof err) == 1,
            "re-install over existing binary + .sig succeeds");
      CHECK(dp_verify_module_file(inst_path, NULL, &pol, err, sizeof err) == 1,
            "re-installed module + .sig verify cleanly");

      /* Test 12-hour TTL update cache + outdated game / launcher detection */
      char cache_prof[512];
      snprintf(cache_prof, sizeof cache_prof, "%s/upd_cache_prof", work_dir);
      /* Overwrite installed module with older dummy bytes so it reports as outdated */
      FILE *of = fopen(inst_path, "wb");
      CHECK(of != NULL, "write stale module for update check");
      fwrite("OLDMOD", 1u, 6u, of);
      fclose(of);

      dp_update_check_result *ures = (dp_update_check_result *)calloc(1u, sizeof *ures);
      CHECK(ures != NULL, "alloc update check result");
      const uint64_t t0 = 1700000000000ULL;
      CHECK(dp_downloads_check_updates_cached(cache_prof, rel_dir, inst_dir, "0.1.0", &pol,
                                              t0, 0, NULL, ures, NULL, err, sizeof err) == 1,
            "initial cached update check succeeds");
      CHECK(ures->from_cache == 0 && ures->not_modified == 0, "initial check fetched fresh manifest");
      CHECK(ures->outdated_count == 1u && strcmp(ures->outdated_game_ids[0], dlist->items[0].game_id) == 0,
            "outdated game detected cleanly");
      if (dlist->launcher.present) {
        CHECK(ures->launcher_update_available == 1, "newer launcher detected cleanly");
      }

      /* Within 12h TTL: returns immediately from cache */
      CHECK(dp_downloads_check_updates_cached(cache_prof, rel_dir, inst_dir, "0.1.0", &pol,
                                              t0 + 3600000ULL, 0, NULL, ures, NULL, err, sizeof err) == 1,
            "within-TTL update check succeeds from cache");
      CHECK(ures->from_cache == 1 && ures->not_modified == 0 && ures->outdated_count == 1u,
            "within-TTL check served from cache");

      /* After launcher self-update (higher current_version), cached result clears launcher_update_available */
      CHECK(dp_downloads_check_updates_cached(cache_prof, rel_dir, inst_dir, "9.9.9", &pol,
                                              t0 + 3700000ULL, 0, NULL, ures, NULL, err, sizeof err) == 1,
            "higher version check within TTL");
      CHECK(ures->from_cache == 1 && ures->launcher_update_available == 0,
            "higher current version clears launcher_update_available from cache");

      /* After 12h TTL expiry: re-fetches manifest cleanly */
      CHECK(dp_downloads_check_updates_cached(cache_prof, rel_dir, inst_dir, "0.1.0", &pol,
                                              t0 + DP_UPDATES_TTL_MS + 1000ULL, 0, NULL, ures, NULL, err, sizeof err) == 1,
            "expired-TTL update check re-fetches");
      CHECK(ures->from_cache == 0 && ures->outdated_count == 1u, "expired-TTL fetched fresh manifest");

#ifndef _WIN32
      /* Real loopback HTTP ETag / If-Modified-Since -> HTTP 304 Not Modified test */
      {
        int srv = socket(AF_INET, SOCK_STREAM, 0);
        CHECK(srv >= 0, "create loopback test socket");
        int one = 1;
        (void)setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof addr);
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        CHECK(bind(srv, (struct sockaddr *)&addr, sizeof addr) == 0, "bind loopback");
        socklen_t alen = sizeof addr;
        CHECK(getsockname(srv, (struct sockaddr *)&addr, &alen) == 0, "getsockname");
        uint16_t srv_port = ntohs(addr.sin_port);
        CHECK(listen(srv, 8) == 0, "listen loopback");

        uint8_t *raw_man = NULL, *raw_msig = NULL;
        size_t raw_man_len = 0u, raw_msig_len = 0u;
        CHECK(read_all(manifest_path, &raw_man, &raw_man_len) &&
              read_all(manifest_sig_path, &raw_msig, &raw_msig_len), "read manifest+sig for http test");

        pid_t pid = fork();
        if (pid == 0) {
          /* Serve 4 requests: GET manifest, GET .sig, HEAD manifest (200+ETag), HEAD manifest (304 on If-None-Match) */
          for (int r = 0; r < 4; r++) {
            int c = accept(srv, NULL, NULL);
            if (c < 0) break;
            char req[2048];
            ssize_t n = recv(c, req, sizeof req - 1u, 0);
            if (n > 0) {
              req[n] = '\0';
              if (strncmp(req, "HEAD ", 5) == 0) {
                if (strstr(req, "If-None-Match: \"dp-etag-v1\"") != NULL) {
                  const char *r304 =
                    "HTTP/1.1 304 Not Modified\r\n"
                    "ETag: \"dp-etag-v1\"\r\n"
                    "Last-Modified: Tue, 29 Dec 2026 00:00:00 GMT\r\n"
                    "Connection: close\r\n\r\n";
                  (void)send(c, r304, strlen(r304), 0);
                } else {
                  const char *r200 =
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json\r\n"
                    "ETag: \"dp-etag-v1\"\r\n"
                    "Last-Modified: Tue, 29 Dec 2026 00:00:00 GMT\r\n"
                    "Connection: close\r\n\r\n";
                  (void)send(c, r200, strlen(r200), 0);
                }
              } else if (strstr(req, "modules-manifest.json.sig") != NULL) {
                char h[256];
                int hl = snprintf(h, sizeof h,
                  "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", raw_msig_len);
                (void)send(c, h, (size_t)hl, 0);
                (void)send(c, raw_msig, raw_msig_len, 0);
              } else {
                char h[256];
                int hl = snprintf(h, sizeof h,
                  "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nETag: \"dp-etag-v1\"\r\n"
                  "Last-Modified: Tue, 29 Dec 2026 00:00:00 GMT\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
                  raw_man_len);
                (void)send(c, h, (size_t)hl, 0);
                (void)send(c, raw_man, raw_man_len, 0);
              }
            }
            close(c);
          }
          close(srv);
          _exit(0);
        }
        close(srv);
        free(raw_man);
        free(raw_msig);

        char http_src[128], http_prof[512];
        snprintf(http_src, sizeof http_src, "http://127.0.0.1:%u", (unsigned)srv_port);
        snprintf(http_prof, sizeof http_prof, "%s/http_cache_prof", work_dir);
        CHECK(dp_downloads_check_updates_cached(http_prof, http_src, inst_dir, "0.1.0", &pol,
                                                t0, 0, NULL, ures, NULL, err, sizeof err) == 1,
              "HTTP initial update check populates ETag");
        CHECK(strcmp(ures->etag, "\"dp-etag-v1\"") == 0 &&
              strcmp(ures->last_modified, "Tue, 29 Dec 2026 00:00:00 GMT") == 0,
              "captured ETag and Last-Modified headers");
        CHECK(dp_downloads_check_updates_cached(http_prof, http_src, inst_dir, "0.1.0", &pol,
                                                t0 + DP_UPDATES_TTL_MS + 5000ULL, 0, NULL, ures, NULL, err, sizeof err) == 1,
              "HTTP conditional revalidation receives 304 Not Modified");
        CHECK(ures->from_cache == 1 && ures->not_modified == 1 && ures->outdated_count == 1u,
              "HTTP 304 reused cached status and bumped checked_at_ms");
        int wstatus = 0;
        (void)waitpid(pid, &wstatus, 0);
      }
#endif
      free(ures);
    }
    free(dlist);
  }

  free(mod_bytes);
  free(man);
  free(msig);
  return 0;
}

static int test_downloads_ui_render(void) {
  dp_download_list *list = (dp_download_list *)calloc(1u, sizeof *list);
  dp_downloads_ui *ui = (dp_downloads_ui *)calloc(1u, sizeof *ui);
  CHECK(list != NULL && ui != NULL, "alloc downloads UI test state");

  list->count = 2u;
  snprintf(list->items[0].game_id, sizeof list->items[0].game_id, "sonic-advance");
  snprintf(list->items[0].title, sizeof list->items[0].title, "Sonic Advance Dreamport");
  snprintf(list->items[0].platform, sizeof list->items[0].platform, "Game Boy Advance");
  snprintf(list->items[0].year, sizeof list->items[0].year, "2001");
  list->items[0].state = DP_DL_STATE_AVAILABLE;

  snprintf(list->items[1].game_id, sizeof list->items[1].game_id, "sonic-advance-2");
  snprintf(list->items[1].title, sizeof list->items[1].title, "Sonic Advance 2 Dreamport");
  snprintf(list->items[1].platform, sizeof list->items[1].platform, "Game Boy Advance");
  snprintf(list->items[1].year, sizeof list->items[1].year, "2002");
  list->items[1].state = DP_DL_STATE_UPDATE;

  dp_downloads_ui_init(ui);
  dp_downloads_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame frame_light;
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_light);
  CHECK(frame_light.width == 640 && frame_light.height == 400, "640x400 frame");
  uint32_t bg_light = ui->pixels[0];

  dp_downloads_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_downloads_ui_set_note(ui, "Verified", 0);
  dp_frame frame_dark;
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t bg_dark = ui->pixels[0];
  CHECK(bg_light != bg_dark, "Light and Dark theme colors differ");

  int idx = -1;
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_DOWN, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Down moves selection");
  CHECK(ui->selected == 1, "selected row 1");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_INSTALL && idx == 1, "Activate triggers install");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_REPORT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_REFRESH, "R triggers refresh");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_BACK, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_BACK, "Back triggers exit");

  list->count = 0u;
  dp_downloads_ui_set_loading(ui, 0);
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t idle_sum = 0u;
  for (int i = 0; i < 640 * 400; i++) idle_sum ^= ui->pixels[i] * (uint32_t)(i + 1);
  dp_downloads_ui_set_loading(ui, 1);
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t load_sum = 0u;
  for (int i = 0; i < 640 * 400; i++) load_sum ^= ui->pixels[i] * (uint32_t)(i + 1);
  CHECK(idle_sum != load_sum, "loading state renders distinct message while fetching");

  dp_downloads_ui_set_loading(ui, 0);
  list->launcher.present = 1;
  snprintf(list->launcher.version, sizeof list->launcher.version, "0.2.0");
  snprintf(list->launcher.target, sizeof list->launcher.target, "linux-x64");
  snprintf(list->launcher.filename, sizeof list->launcher.filename, "dreamports-launcher");
  list->launcher.size_bytes = 2048u * 1024u;
  list->launcher.state = DP_DL_STATE_UPDATE;
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t l_sum = 0u;
  for (int i = 0; i < 640 * 400; i++) l_sum ^= ui->pixels[i] * (uint32_t)(i + 1);
  CHECK(l_sum != idle_sum, "launcher-only manifest renders launcher update row");

  list->count = 1u;
  ui->selected = 0;
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_UPDATE_LAUNCHER,
        "row 0 triggers launcher update");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_DOWN, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "Down moves from launcher row to first game");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_INSTALL && idx == 0,
        "row 1 installs game index 0 when launcher row is present");

  /* Sources sub-view: open, edit input, add, browse folder, reorder, remove, reset, and return */
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_SETTINGS, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_OPEN_SOURCES,
        "S opens Release sources sub-view");
  CHECK(ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES, "view_mode switched to sources");
  dp_downloads_ui_set_sources(ui, "https://example.org/rel\n/tmp/dreamports-rel", 0);
  CHECK(ui->source_count == 2 && !ui->sources_are_default, "custom sources populated");
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t src_sum = 0u;
  for (int i = 0; i < 640 * 400; i++) src_sum ^= ui->pixels[i] * (uint32_t)(i + 1);
  CHECK(src_sum != l_sum, "Sources view renders distinct screen");

  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "Enter on source input begins typing");
  CHECK(ui->source_editing == 1, "source_editing active");
  dp_downloads_ui_text_input(ui, "rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P", 0);
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_SOURCE_ADD,
        "Enter while editing submits source");
  dp_downloads_ui_clear_source_input(ui);
  CHECK(ui->source_input[0] == '\0' && ui->source_editing == 0, "cleared source input");

  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_RIGHT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Right selects Add");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_RIGHT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Right selects Folder");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_SOURCE_BROWSE_FOLDER,
        "Activate on Folder triggers folder picker");

  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_DOWN, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Down to source row 0");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_DOWN, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Down to source row 1");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_LEFT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Left to Dn");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_LEFT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Left to Up");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_SOURCE_MOVE_UP && idx == 1,
        "Activate on Up emits move up for row 1");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_HOME, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE, "Home selects Reset defaults");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_SOURCE_RESET,
        "Activate on Reset defaults emits reset");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_BACK, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_CLOSE_SOURCES,
        "Back in Sources returns to Games view");
  CHECK(ui->view_mode == DP_DOWNLOADS_VIEW_GAMES, "view_mode restored to games");
  CHECK(ui->selected == 1, "returning from Sources preserves game list selection");
  CHECK(dp_downloads_ui_take_sound(ui) == DP_UI_SND_CLOSE, "closing Sources emits CLOSE sound");

  /* Verify TAB_NEXT no longer misfires Refresh */
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_TAB_NEXT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "DP_UI_TAB_NEXT must not trigger Refresh");

  /* Verify unified focus model works when list is empty (cnt == 0) */
  list->count = 0u;
  list->launcher.present = 0;
  ui->focus_zone = 0;
  dp_downloads_ui_set_keyed(ui, 1);
  CHECK(ui->keyed == 1, "set_keyed sets keyed flag");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_REFRESH,
        "empty list default focus activates Refresh");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_LEFT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE && ui->focus_sources == 1,
        "Left on empty list moves from Refresh to Sources");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_DOWN, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE && ui->focus_back == 1,
        "Down from header on empty list focuses Back");
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_BACK,
        "Activate on Back returns BACK");

  /* Loading disables Refresh and animates dots over ticks */
  dp_downloads_ui_set_loading(ui, 1);
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_REPORT, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "Refresh shortcut blocked while loading");
  CHECK(dp_downloads_ui_take_sound(ui) == DP_UI_SND_EMPTY, "blocked refresh emits EMPTY");
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t dot0 = 0u;
  for (int i = 0; i < 640 * 400; i++) dot0 ^= ui->pixels[i] * (uint32_t)(i + 1);
  dp_downloads_ui_tick(ui, 350u);
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  uint32_t dot1 = 0u;
  for (int i = 0; i < 640 * 400; i++) dot1 ^= ui->pixels[i] * (uint32_t)(i + 1);
  CHECK(dot0 != dot1, "loading dots animate across tick");
  dp_downloads_ui_set_loading(ui, 0);

  /* Busy state blocks installs/refresh and renders banner */
  list->count = 1u;
  list->items[0].state = DP_DL_STATE_INSTALLED;
  ui->focus_zone = 0;
  ui->selected = 0;
  dp_downloads_ui_set_busy(ui, 1, "Installing Sonic Advance");
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_ACTIVATE, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "Activate blocked while busy");
  CHECK(dp_downloads_ui_take_sound(ui) == DP_UI_SND_EMPTY, "busy activate emits EMPTY");
  dp_downloads_ui_set_busy(ui, 0, NULL);

  /* UTF-8 input and full-codepoint backspace in Sources + narrow stacked layout + drag hover + PAD/TOUCH */
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_SETTINGS, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_OPEN_SOURCES,
        "re-open Sources for UTF-8 test");
  ui->source_editing = 1;
  dp_downloads_ui_text_input(ui, "/juegos/caf\xC3\xA9", 0);
  CHECK(strcmp(ui->source_input, "/juegos/caf\xC3\xA9") == 0, "UTF-8 multi-byte sequence accepted");
  dp_downloads_ui_text_input(ui, NULL, 1);
  CHECK(strcmp(ui->source_input, "/juegos/caf") == 0, "backspace removes full UTF-8 codepoint");
  dp_downloads_ui_set_viewport(ui, 360, 640);
  dp_downloads_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  dp_downloads_ui_set_drag_hover(ui, 1);
  dp_downloads_ui_render(ui, list, "linux-x64", &frame_dark);
  CHECK(frame_dark.width == 360 && frame_dark.height == 640, "narrow Sources + drag hover render");
  dp_downloads_ui_set_drag_hover(ui, 0);

  /* Closing animation blocks input */
  dp_downloads_ui_begin_close(ui, DP_MOTION_FULL);
  CHECK(dp_downloads_ui_step_input(ui, list, DP_UI_BACK, 0, 0, 0, &idx) == DP_DOWNLOADS_ACT_NONE,
        "input ignored while closing");

  dp_downloads_ui_free(ui);
  free(ui);
  free(list);
  return 0;
}

static int test_real_seed(
  const char *seed_origin,
  const char *rid,
  const char *branch,
  const char *file_path,
  const char *expected_sha256
) {
  char base[512];
  char sha[41];
  char err[256];
  CHECK(dp_downloads_resolve_radicle_base(seed_origin, rid, branch, NULL,
                                          base, sizeof base, sha, sizeof sha,
                                          err, sizeof err) == 1,
        err[0] ? err : "resolve real Radicle seed base");
  CHECK(strlen(sha) == 40u, "resolved real seed branch commit SHA-1");

  const char *after_scheme = strstr(base, "://");
  CHECK(after_scheme != NULL, "base URL scheme");
  const char *slash = strchr(after_scheme + 3, '/');
  CHECK(slash != NULL, "base URL path");
  char origin[512];
  char req_path[1024];
  snprintf(origin, sizeof origin, "%.*s", (int)(slash - base), base);
  snprintf(req_path, sizeof req_path, "%.511s/%.255s", slash, file_path);

  dp_http_req req;
  dp_http_res res;
  memset(&req, 0, sizeof req);
  memset(&res, 0, sizeof res);
  req.method = "GET";
  req.server_url = origin;
  req.path_query = req_path;
  req.max_redirects = DP_NET_MAX_REDIRECTS;
  req.max_response_bytes = DP_NET_MAX_RESPONSE_BYTES;
  req.accept = "application/octet-stream";
  req.timeout_ms = 20000;
  CHECK(dp_http_request(&req, &res, err, sizeof err) == 1, err[0] ? err : "fetch raw file from real seed");
  CHECK(res.status_code == 200 && res.body_len > 0u, "HTTP 200 fetching raw file from real seed");

  uint8_t digest[32];
  char hex[65];
  dp_net_sha256(res.body, res.body_len, digest);
  dp_ed25519_bytes_to_hex(digest, sizeof digest, hex);
  dp_http_res_free(&res);
  CHECK(strcmp(hex, expected_sha256) == 0, "real Radicle seed file SHA-256 matches repository file");

  char rad_source[768];
  snprintf(rad_source, sizeof rad_source, "rad://%.*s/%.80s#%.80s",
           (int)(slash - (after_scheme + 3)), after_scheme + 3, rid, branch);
  dp_download_list *list = (dp_download_list *)calloc(1u, sizeof *list);
  CHECK(list != NULL, "alloc download list");
  int fetched = dp_downloads_fetch_manifest(rad_source, NULL, list, err, sizeof err);
  free(list);
  CHECK(fetched == 0, "repo without published releases manifest returns 0 cleanly");
  CHECK(err[0] != '\0', "non-empty diagnostic on absent manifest");
  printf("real seed ok: %s -> %s (%s)\n", rad_source, sha, file_path);
  return 0;
}

static int test_update_cache_and_relaunch(const char *argv0) {
  (void)argv0;
#ifndef _WIN32
  char marker[512];
  const char *slash = argv0 ? strrchr(argv0, '/') : NULL;
  if (slash && (size_t)(slash - argv0) < 400u) {
    snprintf(marker, sizeof marker, "%.*s/relaunch-probe-%lu.txt",
             (int)(slash - argv0), argv0, (unsigned long)getpid());
  } else {
    snprintf(marker, sizeof marker, "relaunch-probe-%lu.txt", (unsigned long)getpid());
  }
  remove(marker);
  pid_t pid = fork();
  if (pid == 0) {
    char *child_argv[4];
    child_argv[0] = (char *)argv0;
    child_argv[1] = (char *)"--relaunch-probe";
    child_argv[2] = marker;
    child_argv[3] = NULL;
    (void)dp_downloads_relaunch_self(3, child_argv);
    _exit(99);
  }
  CHECK(pid > 0, "fork for relaunch probe");
  int st = 0;
  CHECK(waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0,
        "dp_downloads_relaunch_self execv succeeded");
  FILE *mf = fopen(marker, "rb");
  CHECK(mf != NULL, "relaunch probe marker file written");
  char mbuf[32];
  size_t mlen = fread(mbuf, 1u, sizeof mbuf - 1u, mf);
  fclose(mf);
  remove(marker);
  mbuf[mlen] = '\0';
  CHECK(strcmp(mbuf, "RELAUNCH_OK") == 0, "relaunch probe marker content matches");
#endif
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "--relaunch-probe") == 0) {
    FILE *f = fopen(argv[2], "wb");
    if (!f) return 2;
    fwrite("RELAUNCH_OK", 1u, 11u, f);
    fclose(f);
    return 0;
  }
  if (argc >= 7 && strcmp(argv[1], "--real-seed") == 0) {
    return test_real_seed(argv[2], argv[3], argv[4], argv[5], argv[6]);
  }
  if (test_sha512_vectors() != 0) return 1;
  if (test_rfc8032_ed25519() != 0) return 1;
  if (test_validation_and_redirects() != 0) return 1;
  if (test_manifest_freshness() != 0) return 1;
  if (test_downloads_ui_render() != 0) return 1;
  if (test_update_cache_and_relaunch(argc > 0 ? argv[0] : "") != 0) return 1;
  if (argc >= 6) {
    const char *lpath = argc >= 8 ? argv[6] : NULL;
    const char *lver = argc >= 8 ? argv[7] : NULL;
    if (test_signed_artifacts(argv[1], argv[2], argv[3], argv[4], argv[5], lpath, lver) != 0) return 1;
  }
  printf("downloads tests passed\n");
  return 0;
}
