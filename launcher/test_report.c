/*
 * Unit tests for Dreamports launcher problem reporting (recorder, RFC 1951
 * deflate-raw + Base64, base-36 held encoding, local report files, archive
 * exclusion, and 640x400 report UI).
 *
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
#include "report_ui.h"
#include "controls.h"
#include "net.h"
#include "profile.h"
#include "profile_archive.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

static int fail(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  return 1;
}

#define CHECK(cond, msg) do { if (!(cond)) return fail(msg); } while (0)

/** Asks the page server for `path` as a browser does, into `res`. Returns 1 when it answered. */
static int ask_page(const char *url, const char *path, dp_http_res *res) {
  char origin[64];
  const char *slash = strchr(url + strlen("http://"), '/');
  if (!slash || (size_t)(slash - url) >= sizeof origin) return 0;
  memcpy(origin, url, (size_t)(slash - url));
  origin[slash - url] = '\0';
  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = origin;
  req.path_query = path ? path : slash;
  req.accept = "text/html";
  req.timeout_ms = 3000;
  char err[256];
  memset(res, 0, sizeof *res);
  return dp_http_request(&req, res, err, sizeof err);
}

static int test_hand_over(const dp_report_session *rec) {
  char url[96], other[96], err[256];
  dp_http_res res;
  CHECK(dp_net_serve_end(0) == 1, "nothing is being served");
  CHECK(dp_report_hand_over(rec, DP_REPORT_REASON_STOPPED, "https://dreamports.net/", url, sizeof url, err, sizeof err), "page served");
  CHECK(strncmp(url, "http://127.0.0.1:", 17u) == 0 && strlen(strrchr(url, '/')) == 23u, "at this computer, by a word of 22 letters");
  CHECK(ask_page(url, "/", &res) && res.status_code == 404 && !strstr(res.body, "report"), "nothing without the word");
  dp_http_res_free(&res);
  CHECK(ask_page(url, "/callback?code=1&state=2", &res) && res.status_code == 404, "nor at the sign-in's address");
  dp_http_res_free(&res);
  for (int i = 0; i < 2; i++) {
    CHECK(ask_page(url, NULL, &res) && res.status_code == 200, "the page, as often as it's asked for");
    CHECK(strstr(res.body, "<form method=\"post\" action=\"https://dreamports.net/report/\">") != NULL, "its form goes to the site");
    CHECK(strstr(res.body, "&quot;reason&quot;:&quot;stopped&quot;") != NULL && !strstr(res.body, "\"reason\""), "with the report inside a field");
    dp_http_res_free(&res);
  }
  /* another report takes the place of the one before */
  CHECK(dp_report_hand_over(rec, DP_REPORT_REASON_LOOKED, "https://dreamports.net", other, sizeof other, err, sizeof err), "another page");
  CHECK(strcmp(strrchr(url, '/'), strrchr(other, '/')) != 0, "at another address");
  CHECK(!ask_page(url, NULL, &res) || res.status_code == 404, "the first is gone");
  dp_http_res_free(&res);
  CHECK(dp_net_serve_end(50) == 0, "no browser took it in the time given");
  CHECK(!ask_page(other, NULL, &res), "and nobody answers any more");
  CHECK(dp_report_hand_over(rec, DP_REPORT_REASON_LOOKED, "http://127.0.0.1:8787", other, sizeof other, err, sizeof err) &&
          ask_page(other, NULL, &res) && res.status_code == 200, "a third");
  dp_http_res_free(&res);
  CHECK(dp_net_serve_end(5000) == 1, "taken, so there's nothing to wait for");
  CHECK(!dp_report_hand_over(rec, DP_REPORT_REASON_LOOKED, "http://dreamports.net", other, sizeof other, err, sizeof err) && !other[0],
        "never to a site that isn't secure");
  return 0;
}

static int pack_save_cli(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "cannot open %s\n", path);
    return 1;
  }
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz < 0) {
    fclose(f);
    return 1;
  }
  uint8_t *buf = sz > 0 ? (uint8_t *)malloc((size_t)sz) : NULL;
  if (sz > 0 && (!buf || fread(buf, 1u, (size_t)sz, f) != (size_t)sz)) {
    free(buf);
    fclose(f);
    return 1;
  }
  fclose(f);

  uint8_t *zdata = NULL;
  size_t zlen = 0u;
  if (!dp_deflate_raw(buf, (size_t)sz, &zdata, &zlen)) {
    free(buf);
    return 1;
  }
  free(buf);
  char *b64 = NULL;
  size_t b64len = 0u;
  if (!dp_base64_encode(zdata, zlen, &b64, &b64len)) {
    free(zdata);
    return 1;
  }
  free(zdata);
  printf("%s\n", b64);
  free(b64);
  return 0;
}

static int run_self_tests(const char *tmp_dir) {
  /* 1. Version slug & save key helpers */
  char ver[96];
  char skey[48];
  CHECK(dp_report_version_of("sonic-advance", ver, sizeof ver) && strcmp(ver, "sonic-advance/c") == 0,
        "sonic-advance version appends /c");
  CHECK(dp_report_version_of("mega-man/c", ver, sizeof ver) && strcmp(ver, "mega-man/c") == 0,
        "already-versioned slug kept");
  CHECK(dp_report_version_of("Made_Up Game!", ver, sizeof ver) && strcmp(ver, "made-up-game/c") == 0,
        "sanitizes irregular game id");
  CHECK(dp_report_save_key_of("sonic-advance", skey, sizeof skey) && strcmp(skey, "sonic-advance.save") == 0,
        "save key matches expected <game>.save");

  dp_report_reason pr;
  CHECK(dp_report_reason_parse("looked", &pr) && pr == DP_REPORT_REASON_LOOKED, "parse looked");
  CHECK(dp_report_reason_parse("sounded", &pr) && pr == DP_REPORT_REASON_SOUNDED, "parse sounded");
  CHECK(dp_report_reason_parse("stopped", &pr) && pr == DP_REPORT_REASON_STOPPED, "parse stopped");
  CHECK(dp_report_reason_parse("other", &pr) && pr == DP_REPORT_REASON_OTHER, "parse other");
  CHECK(!dp_report_reason_parse("unknown", &pr), "reject invalid reason");

  /* 2. Session recorder: unsorted buttons sorted stably + base-36 held encoding */
  static const char *const BTN_NAMES[4] = { "B", "A", "Start", "Up" };
  dp_module_info info;
  memset(&info, 0, sizeof info);
  info.game_id = "sonic-advance";
  info.title = "Sonic Advance";
  info.console_id = "made-up";
  info.screen_width = 240;
  info.screen_height = 160;
  info.buttons = BTN_NAMES;
  info.button_count = 4u;

  dp_report_session *rec = (dp_report_session *)calloc(1u, sizeof *rec);
  CHECK(rec != NULL, "alloc rec");
  CHECK(dp_report_session_init(rec, &info, "lvl=1&bad character"), "init session");
  CHECK(strcmp(rec->start_point, "lvl=1&bad_character") == 0, "sanitized start point");
  /* Sorted alphabetical order of [B, A, Start, Up]: A(0), B(1), Start(2), Up(3) */
  CHECK(strcmp(rec->button_names[0], "A") == 0 && strcmp(rec->button_names[1], "B") == 0,
        "buttons sorted alphabetically");

  for (uint32_t f = 0u; f < 320u; f++) {
    uint32_t raw = 0u;
    if (f >= 30u && f < 66u) raw |= (1u << 1);       /* raw bit 1 = 'A' */
    if (f >= 50u && f < 66u) raw |= (1u << 0);       /* raw bit 0 = 'B' */
    CHECK(dp_report_session_record_frame(rec, raw), "record frame");
  }
  CHECK(rec->frames == 320u, "recorded 320 frames");
  CHECK(rec->change_count == 4u, "4 transitions (0, 30, 50, 66)");

  char pbtns[DP_REPORT_MOST_BUTTONS][24];
  uint32_t pbtn_cnt = 0u;
  char *held = NULL;
  char err[256];
  CHECK(dp_report_pack_held(rec, pbtns, &pbtn_cnt, &held, err, sizeof err), "pack_held");
  CHECK(pbtn_cnt == 2u, "only used buttons included");
  CHECK(strcmp(pbtns[0], "A") == 0 && strcmp(pbtns[1], "B") == 0, "compact button array");
  /* Frame 0: 0.0; Frame 30 (gap 30 = u in base 36): u.1; Frame 50 (gap 20 = k): k.3; Frame 66 (gap 16 = g): g.0 */
  CHECK(strcmp(held, "0.0,u.1,k.3,g.0") == 0, "base36 held matches kit/gba/report.js");
  free(held);

  /* 3. Too short (< 300 frames) rejected for site submission */
  dp_report_session *short_rec = (dp_report_session *)calloc(1u, sizeof *short_rec);
  CHECK(short_rec != NULL && dp_report_session_init(short_rec, &info, ""), "init short_rec");
  for (uint32_t f = 0u; f < 299u; f++) CHECK(dp_report_session_record_frame(short_rec, 0u), "record short");
  char *short_json = NULL;
  size_t short_len = 0u;
  CHECK(!dp_report_build_json(short_rec, DP_REPORT_REASON_LOOKED, 1, &short_json, &short_len, err, sizeof err),
        "reject < 300 frames for site report");
  CHECK(strcmp(err, DP_REPORT_TOO_SHORT_MSG) == 0, "expected too-short message");
  dp_report_session_free(short_rec);
  free(short_rec);

  /* 3b. GBA hardware KEYINPUT bits map back to CONSOLES.gba button names */
  uint32_t gba_btn_cnt = 0u;
  const char *const *gba_btns = dp_controls_console_buttons("gba", &gba_btn_cnt);
  CHECK(gba_btns != NULL && gba_btn_cnt == 10u, "gba buttons lookup");
  dp_module_info gba_info;
  memset(&gba_info, 0, sizeof gba_info);
  gba_info.game_id = "sonic-advance";
  gba_info.title = "Sonic Advance";
  gba_info.console_id = "gba";
  gba_info.screen_width = 240;
  gba_info.screen_height = 160;
  gba_info.buttons = gba_btns;
  gba_info.button_count = gba_btn_cnt;
  dp_report_session *gba_rec = (dp_report_session *)calloc(1u, sizeof *gba_rec);
  CHECK(gba_rec != NULL && dp_report_session_init(gba_rec, &gba_info, ""), "init gba_rec");
  for (uint32_t f = 0u; f < 30u; f++) {
    uint32_t raw = (f >= 10u && f < 20u) ? ((1u << 3) | (1u << 5) | (1u << 9)) : 0u;
    CHECK(dp_report_session_record_frame(gba_rec, raw), "record gba frame");
  }
  CHECK(dp_report_pack_held(gba_rec, pbtns, &pbtn_cnt, &held, err, sizeof err), "gba pack_held");
  CHECK(pbtn_cnt == 3u, "gba 3 pressed buttons");
  CHECK(strcmp(pbtns[0], "L") == 0 && strcmp(pbtns[1], "LEFT") == 0 && strcmp(pbtns[2], "START") == 0,
        "gba KEYINPUT bits map to L, LEFT, START");
  free(held);
  dp_report_session_free(gba_rec);
  free(gba_rec);

  /* 4. Deflate-raw + base64 checks + oversized/incompressible fallbacks */
  const uint8_t one_byte[1] = { 0x42u };
  uint8_t *zd = NULL;
  size_t zl = 0u;
  char *b64 = NULL;
  size_t b64l = 0u;
  CHECK(dp_deflate_raw(one_byte, sizeof one_byte, &zd, &zl) && zl > 0u, "deflate 1 byte");
  CHECK(dp_base64_encode(zd, zl, &b64, &b64l) && (b64l % 4u) == 0u, "b64 1 byte");
  free(zd);
  free(b64);

  /* 128 KiB structured Flash save compresses far below 24,000 base64 chars. */
  uint8_t *flash128 = (uint8_t *)malloc(0x20000u);
  CHECK(flash128 != NULL, "alloc flash128");
  memset(flash128, 0xFF, 0x20000u);
  memcpy(flash128, "SONIC_ADV_SAVE_V1", 17u);
  for (size_t i = 0u; i < 64u; i++) flash128[256u + i] = (uint8_t)(i * 3u);
  CHECK(dp_deflate_raw(flash128, 0x20000u, &zd, &zl), "deflate 128 KiB");
  CHECK(dp_base64_encode(zd, zl, &b64, &b64l), "b64 128 KiB");
  CHECK(b64l > 0u && b64l <= DP_REPORT_MOST_SAVES_PACKED, "128 KiB structured save <= 24000 packed chars");
  free(zd);
  free(b64);

  /* Stored-block fallback on incompressible PRNG bytes > 32 KiB */
  uint8_t *rand32 = (uint8_t *)malloc(32768u);
  CHECK(rand32 != NULL, "alloc rand32");
  uint32_t rng = 0x12345678u;
  for (size_t i = 0u; i < 32768u; i++) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    rand32[i] = (uint8_t)(rng & 0xFFu);
  }
  CHECK(dp_deflate_raw(rand32, 32768u, &zd, &zl), "deflate incompressible 32 KiB");
  CHECK(zl <= 32768u + 16u, "stored-block fallback prevents expansion");
  free(zd);

  /* Over 24,000 packed base64 limit -> keptSave: true with saves:[] */
  rec->initial_save = rand32;
  rec->initial_save_size = 32768u;
  rec->kept_save = 1;
  char *oversize_json = NULL;
  size_t oversize_len = 0u;
  CHECK(dp_report_build_json(rec, DP_REPORT_REASON_OTHER, 1, &oversize_json, &oversize_len, err, sizeof err),
        "build json when packed save exceeds 24000 chars");
  CHECK(strstr(oversize_json, "\"keptSave\":true") != NULL && strstr(oversize_json, "\"saves\":[]") != NULL,
        "oversized packed save drops to saves:[] while keeping keptSave:true");
  free(oversize_json);
  rec->initial_save = NULL;
  rec->initial_save_size = 0u;

  /* 5. Profile reports_dir, pre-session snapshot, atomic local files, and .dpprofile exclusion */
  char *prof_dir1 = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *prof_dir2 = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *sav_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *rep_out = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *dpp_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  dp_profile *p1 = (dp_profile *)calloc(1u, sizeof *p1);
  dp_profile *p2 = (dp_profile *)calloc(1u, sizeof *p2);
  CHECK(prof_dir1 && prof_dir2 && sav_path && rep_out && dpp_path && p1 && p2, "alloc profile test buffers");
  snprintf(prof_dir1, DP_PROFILE_PATH_MAX, "%s/p1", tmp_dir);
  snprintf(prof_dir2, DP_PROFILE_PATH_MAX, "%s/p2", tmp_dir);
  snprintf(dpp_path, DP_PROFILE_PATH_MAX, "%s/export.dpprofile", tmp_dir);

  CHECK(dp_profile_init(p1, prof_dir1, 1, err, sizeof err), "init p1");
  CHECK(dp_profile_init(p2, prof_dir2, 1, err, sizeof err), "init p2");
  CHECK(strstr(p1->reports_dir, "/reports") != NULL || strstr(p1->reports_dir, "\\reports") != NULL,
        "reports_dir populated");
  CHECK(dp_profile_save_path(p1, "sonic-advance", sav_path, DP_PROFILE_PATH_MAX), "save_path");
  FILE *sf = fopen(sav_path, "wb");
  CHECK(sf != NULL && fwrite("BEFORE_PLAY", 1u, 11u, sf) == 11u && fclose(sf) == 0, "write initial .sav");

  CHECK(dp_report_session_snapshot_save(rec, sav_path), "snapshot save");
  CHECK(rec->kept_save == 1 && rec->save_attached == 1 && rec->omitted_save_bytes == 0u &&
        rec->initial_save_size == 11u, "captured 11 pre-session bytes as attached");
  /* Overwrite save file on disk AFTER snapshot, as gameplay would. */
  sf = fopen(sav_path, "wb");
  CHECK(sf != NULL && fwrite("AFTER_GAMEPLAY", 1u, 14u, sf) == 14u && fclose(sf) == 0, "overwrite .sav");
  CHECK(memcmp(rec->initial_save, "BEFORE_PLAY", 11u) == 0, "snapshot isolated from post-start writes");

  CHECK(dp_report_save_to_profile(rec, DP_REPORT_REASON_LOOKED, p1->reports_dir, rep_out, DP_PROFILE_PATH_MAX, err, sizeof err),
        "save_to_profile");
  FILE *rf = fopen(rep_out, "rb");
  CHECK(rf != NULL, "report json created");
  char json_buf[2048];
  size_t rlen = fread(json_buf, 1u, sizeof json_buf - 1u, rf);
  fclose(rf);
  json_buf[rlen] = '\0';
  CHECK(strstr(json_buf, "\"frames\": 320") != NULL && strstr(json_buf, "\"sonic-advance.save\"") != NULL,
        "replayable json carries frames and save reference");

#ifndef _WIN32
  struct stat dst, rst;
  CHECK(stat(p1->reports_dir, &dst) == 0 && (dst.st_mode & 0777) == 0700, "reports dir has mode 0700");
  CHECK(stat(rep_out, &rst) == 0 && (rst.st_mode & 0777) == 0600, "report file has mode 0600");
#endif

  /* Profile export/import MUST exclude reports/ */
  CHECK(!dp_profile_archive_path_valid("reports/report.json"), "archive rejects reports path");
  dp_profile_archive_summary sum;
  CHECK(dp_profile_export(p1, dpp_path, &sum, err, sizeof err), "export p1");
  CHECK(dp_profile_import(p2, dpp_path, &sum, err, sizeof err), "import into p2");
  FILE *chk_absent = fopen(p2->reports_dir, "rb");
  if (chk_absent) fclose(chk_absent);
#ifndef _WIN32
  struct stat st_p2_rep;
  CHECK(stat(p2->reports_dir, &st_p2_rep) != 0, "p2 has no reports directory after import");
#endif
  free(p2);
  free(p1);
  free(dpp_path);
  free(rep_out);
  free(prof_dir2);
  free(prof_dir1);

  /* Over-128-KiB save snapshot degrades cleanly to kept_save=1, save_attached=0, omitted_save_bytes=size */
  memset(flash128, 0xAA, 0x20000u);
  sf = fopen(sav_path, "wb");
  CHECK(sf != NULL && fwrite(flash128, 1u, 0x20000u, sf) == 0x20000u && fwrite("X", 1u, 1u, sf) == 1u && fclose(sf) == 0,
        "write >128KiB save");
  dp_report_session *big_rec = (dp_report_session *)calloc(1u, sizeof *big_rec);
  CHECK(big_rec != NULL && dp_report_session_init(big_rec, &info, ""), "init big_rec");
  CHECK(dp_report_session_snapshot_save(big_rec, sav_path), "snapshot >128KiB save");
  CHECK(big_rec->kept_save == 1 && big_rec->save_attached == 0 && big_rec->omitted_save_bytes == 0x20001u &&
        big_rec->initial_save == NULL && big_rec->initial_save_size == 0u,
        ">128KiB save sets omitted_save_bytes and save_attached=0 without payload");
  for (uint32_t f = 0u; f < 300u; f++) CHECK(dp_report_session_record_frame(big_rec, 0u), "record big_rec frame");
  char *big_json = NULL;
  size_t big_json_len = 0u;
  CHECK(dp_report_build_json(big_rec, DP_REPORT_REASON_LOOKED, 1, &big_json, &big_json_len, err, sizeof err),
        "build json for >128KiB omitted save");
  CHECK(strstr(big_json, "\"keptSave\":true") != NULL && strstr(big_json, "\"saves\":[]") != NULL,
        ">128KiB json keeps wire keptSave:true with empty saves:[]");
  free(big_json);

  dp_report_session *cloned_big = (dp_report_session *)calloc(1u, sizeof *cloned_big);
  CHECK(cloned_big != NULL && dp_report_session_clone(cloned_big, big_rec), "clone big_rec");
  CHECK(cloned_big->save_attached == 0 && cloned_big->omitted_save_bytes == 0x20001u,
        "clone preserves save_attached and omitted_save_bytes");
  dp_report_session_free(cloned_big);
  free(cloned_big);

  /* Incompressible 32 KiB save (> 24000 packed base64 chars) sets save_attached=0 and omitted_save_bytes=32768 */
  sf = fopen(sav_path, "wb");
  CHECK(sf != NULL && fwrite(rand32, 1u, 32768u, sf) == 32768u && fclose(sf) == 0, "write incompressible 32KiB save");
  CHECK(dp_report_session_snapshot_save(big_rec, sav_path), "snapshot incompressible 32KiB save");
  CHECK(big_rec->kept_save == 1 && big_rec->save_attached == 0 && big_rec->omitted_save_bytes == 32768u &&
        big_rec->initial_save != NULL && big_rec->initial_save_size == 32768u,
        ">24000 b64 save marks save_attached=0 and omitted_save_bytes while keeping local copy");
  free(sav_path);
  dp_report_session_free(big_rec);
  free(big_rec);
  free(flash128);
  free(rand32);

  /* 6. Report UI rendering (light & dark) and input transitions */
  dp_report_ui *ui = (dp_report_ui *)calloc(1u, sizeof *ui);
  CHECK(ui != NULL, "alloc report_ui");
  dp_report_ui_init(ui, 1);
  dp_report_ui_set_theme(ui, DP_THEME_LIGHT, DP_THEME_MODE_LIGHT);
  dp_frame f_light;
  dp_report_ui_render(ui, rec, &f_light);
  CHECK(f_light.width == 640 && f_light.height == 400 && f_light.pixels != NULL, "render light 640x400");
  uint32_t bg_light = f_light.pixels[0];

  dp_report_ui_set_theme(ui, DP_THEME_DARK, DP_THEME_MODE_DARK);
  dp_frame f_dark;
  dp_report_ui_render(ui, rec, &f_dark);
  CHECK(f_dark.pixels[0] != bg_light, "dark theme changes background pixels");

  CHECK(dp_report_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_REPORT_ACT_NONE, "move focus down");
  CHECK(dp_report_ui_take_sound(ui) == DP_UI_SND_MOVE, "focus down emits MOVE");
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_NONE, "select reason 1");
  CHECK(dp_report_ui_take_sound(ui) == DP_UI_SND_TICK, "selecting reason emits TICK");
  CHECK(ui->reason == DP_REPORT_REASON_SOUNDED, "reason updated to sounded");
  /* at 640 wide the question over the reasons takes two lines, so the buttons are at 308 to 342 */
  CHECK(dp_report_ui_step_input(ui, 0u, 120, 322, 1) == DP_REPORT_ACT_SAVE_FILE, "click Save as file");
  CHECK(dp_report_ui_step_input(ui, 0u, 380, 322, 1) == DP_REPORT_ACT_SEND, "click Send report");
  CHECK(dp_report_ui_step_input(ui, 0u, 595, 28, 1) == DP_REPORT_ACT_SOUND, "click top-right sound button");
  CHECK(dp_report_ui_step_input(ui, DP_UI_BACK, -1, -1, 0) == DP_REPORT_ACT_BACK, "back returns act_back");

  /* 2D navigation: Reasons(0..3) <-> Action row (Save|Send via Left/Right) <-> Back without skipping */
  dp_report_ui_init(ui, 1);
  dp_report_ui_set_keyed(ui, 1);
  CHECK(ui->keyed == 1, "set_keyed enables focus rings");
  for (int i = 0; i < 4; i++) {
    CHECK(dp_report_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_REPORT_ACT_NONE, "down through reasons");
  }
  CHECK(ui->focus == (int)DP_REPORT_REASON_COUNT, "down past reason 3 lands on Save");
  CHECK(dp_report_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_REPORT_ACT_NONE, "right moves Save -> Send");
  CHECK(ui->focus == (int)DP_REPORT_REASON_COUNT + 1, "focus on Send report");
  CHECK(dp_report_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_REPORT_ACT_NONE && dp_report_ui_take_sound(ui) == DP_UI_SND_EDGE,
        "right past Send clamps with EDGE");
  CHECK(dp_report_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_REPORT_ACT_NONE, "down from Send reaches Back");
  CHECK(ui->focus == (int)DP_REPORT_REASON_COUNT + 2, "focus on Back");
  CHECK(dp_report_ui_step_input(ui, DP_UI_UP, -1, -1, 0) == DP_REPORT_ACT_NONE, "up from Back returns to Send (preserved column)");
  CHECK(ui->focus == (int)DP_REPORT_REASON_COUNT + 1, "preserved Send column");
  CHECK(dp_report_ui_step_input(ui, DP_UI_LEFT, -1, -1, 0) == DP_REPORT_ACT_NONE && ui->focus == (int)DP_REPORT_REASON_COUNT,
        "left switches Send -> Save");
  CHECK(dp_report_ui_step_input(ui, DP_UI_HOME, -1, -1, 0) == DP_REPORT_ACT_NONE && ui->focus == 0, "Home jumps to reason 0");
  CHECK(dp_report_ui_step_input(ui, DP_UI_END, -1, -1, 0) == DP_REPORT_ACT_NONE && ui->focus == (int)DP_REPORT_REASON_COUNT + 2,
        "End jumps to Back");

  /* Disabled / in-flight / duplicate Send rejection */
  ui->focus = (int)DP_REPORT_REASON_COUNT + 1; /* Send */
  dp_report_ui_set_send_state(ui, 0, 0, 0);
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_NONE &&
        dp_report_ui_take_sound(ui) == DP_UI_SND_EMPTY, "disabled send rejected with EMPTY");
  dp_report_ui_set_send_state(ui, 1, 1, 0);
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_NONE &&
        dp_report_ui_take_sound(ui) == DP_UI_SND_EMPTY, "in-flight sending rejected with EMPTY");
  dp_report_ui_set_send_state(ui, 1, 0, 1);
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_NONE &&
        dp_report_ui_take_sound(ui) == DP_UI_SND_EMPTY, "already-sent duplicate send rejected with EMPTY");
  dp_report_ui_set_send_state(ui, 1, 0, 0);
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_SEND, "valid send allowed");

  /* Note kind differentiation and long path render */
  dp_report_ui_set_note(ui, "Menu sounds: On", 0);
  CHECK(ui->note_kind == 0, "info note uses dim kind 0");
  dp_report_ui_set_note(ui, "Saved to /very/long/profile/directory/reports/sonic-advance-2026-12-29-report.json", 0);
  CHECK(ui->note_kind == 1, "saved note uses ok kind 1");
  dp_report_ui_render(ui, rec, &f_dark);
  dp_report_ui_set_note(ui, "Could not save report.", 1);
  CHECK(ui->note_kind == 2, "error note uses err kind 2");

  /* Attachment card, "Include starting save" switch (focus = -1), and post-save "Open reports folder" */
  dp_report_ui_init(ui, 1);
  dp_report_ui_set_viewport(ui, 1280, 760);
  dp_report_ui_sync_session(ui, rec);
  CHECK(ui->can_toggle_save == 1 && dp_report_ui_include_save(ui) == 1, "attached save enables include_save by default");
  CHECK(ui->last_input_count == rec->change_count && ui->est_payload_bytes > 0u, "attachment metadata synced");
  uint32_t est_with_save = ui->est_payload_bytes;
  /* Up from reason 0 moves to focus = -1 (Include starting save) when save is toggleable */
  CHECK(dp_report_ui_step_input(ui, DP_UI_UP, -1, -1, 0) == DP_REPORT_ACT_NONE && ui->focus == -1,
        "Up from Reason 0 focuses Include starting save switch");
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_TOGGLE_SAVE,
        "Activate toggles Include starting save");
  CHECK(dp_report_ui_include_save(ui) == 0 && ui->est_payload_bytes < est_with_save,
        "toggling save off updates include_save and shrinks payload estimate");
  CHECK(dp_report_ui_step_input(ui, DP_UI_DOWN, -1, -1, 0) == DP_REPORT_ACT_NONE && ui->focus == 0,
        "Down from save switch returns to Reason 0");
  dp_report_ui_render(ui, rec, &f_light);
  CHECK(dp_report_ui_include_save(ui) == 0, "subsequent render preserves player's toggled-off include_save choice");
  /* Post-save "Open reports folder" stays hidden until dp_report_ui_set_saved_folder() is called */
  ui->focus = (int)DP_REPORT_REASON_COUNT + 1; /* Send */
  CHECK(dp_report_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_REPORT_ACT_NONE &&
        dp_report_ui_take_sound(ui) == DP_UI_SND_EDGE, "Open reports folder hidden before set_saved_folder");
  dp_report_ui_set_saved_folder(ui, "/tmp/demo/reports");
  dp_report_ui_render(ui, rec, &f_light);
  CHECK(dp_report_ui_step_input(ui, DP_UI_RIGHT, -1, -1, 0) == DP_REPORT_ACT_NONE &&
        ui->focus == (int)DP_REPORT_REASON_COUNT + 3, "Right from Send reaches revealed Open reports folder button");
  CHECK(dp_report_ui_step_input(ui, DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_OPEN_FOLDER,
        "activating Open reports folder emits DP_REPORT_ACT_OPEN_FOLDER");
  /* Omitted >128 KiB save disables toggle cleanly */
  dp_report_ui_set_save_omitted_bytes(ui, 0x20001u);
  CHECK(ui->can_toggle_save == 0 && dp_report_ui_include_save(ui) == 0, "omitted save disables toggle");

  /* Closing guard blocks input */
  dp_report_ui_begin_close(ui, DP_MOTION_FULL);
  CHECK(dp_report_ui_step_input(ui, DP_UI_BACK | DP_UI_ACTIVATE, -1, -1, 0) == DP_REPORT_ACT_NONE,
        "input ignored while closing");
  dp_report_ui_free(ui);
  free(ui);

  /* 7. The page that hands a report to the player's browser, which nobody else can find */
  if (test_hand_over(rec) != 0) return 1;

  dp_report_session_free(rec);
  free(rec);
  printf("test_report ok\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "--pack-save") == 0) {
    return pack_save_cli(argv[2]);
  }
  if (argc >= 3 && strcmp(argv[1], "--self-test") == 0) {
    return run_self_tests(argv[2]);
  }
  fprintf(stderr, "Usage: %s --self-test <tmp_dir> | --pack-save <file.bin>\n", argv[0]);
  return 2;
}
