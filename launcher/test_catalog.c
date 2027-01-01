/*
 * Standalone unit and integration tests for launcher/catalog.c and launcher/catalog_ui.c.
 * Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* nanosleep under -std=c11 */
#endif

#include "catalog.h"
#include "catalog_ui.h"
#include "verify.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

static void fail_msg(const char *msg) {
  fprintf(stderr, "FAIL: %s\n", msg);
  exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail_msg(msg); } while (0)

static void test_entry_parser(void) {
  /* BOM + CRLF + nested ownCopy + glow + extras with sub-blocks + folded text */
  const char *sonic =
    "\xEF\xBB\xBF"
    "---\r\n"
    "# leading comment\r\n"
    "title: Sonic Advance Dreamport\r\n"
    "platform: Game Boy Advance\r\n"
    "year: 2001\r\n"
    "developer: Dimps, Sonic Team # studio\r\n"
    "publisher: Sega\r\n"
    "summary: >\r\n"
    "  Plays on your device.\r\n"
    "  No browser needed.\r\n"
    "needs: A Sonic Advance (USA) ROM (.gba)\r\n"
    "controls: [keyboard, controller, touch]\r\n"
    "ownCopy:\r\n"
    "  confirm: \"I own Sonic Advance\"\r\n"
    "extras:\r\n"
    "  - name: Widescreen\r\n"
    "    icon: aspect-ratio\r\n"
    "    text: See more of each act cleanly.\r\n"
    "    screen:\r\n"
    "      clip: /media/sonic-widescreen\r\n"
    "      still: /media/sonic-widescreen-still.webp\r\n"
    "  - name: Boost Mode\r\n"
    "    text: \"Break into an \\\"even faster\\\" run.\"\r\n"
    "    needs: Sonic Advance 2\r\n"
    "    icon: speed-fast\r\n"
    "lead: NahuelGenchi\r\n"
    "kit: gba\r\n"
    "issue: 146\r\n"
    "preview: https://preview.example/sonic\r\n"
    "facts:\r\n"
    "  - label: Article\r\n"
    "    href: https://nahuelgenchi.com/gaming/onsoku-advance/\r\n"
    "sources:\r\n"
    "  - name: mGBA window drawing\r\n"
    "    href: https://github.com/mgba-emu/mgba\r\n"
    "    license: MPL-2.0\r\n"
    "    use: code\r\n"
    "glow: '#8fd1ff'\r\n"
    "---\r\n"
    "## Notes\r\n"
    "Body text kept.\r\n";

  dp_entry_meta *mp = (dp_entry_meta *)calloc(1u, sizeof *mp);
  CHECK(mp != NULL, "alloc entry_meta");
  CHECK(dp_entry_parse_text(sonic, strlen(sonic), mp), "parse valid Sonic entry");
  CHECK(mp->has_frontmatter == 1, "has_frontmatter");
  CHECK(strcmp(mp->title, "Sonic Advance Dreamport") == 0, "title");
  CHECK(strcmp(mp->platform, "Game Boy Advance") == 0, "platform");
  CHECK(strcmp(mp->year, "2001") == 0, "year");
  CHECK(strcmp(mp->developer, "Dimps, Sonic Team") == 0, "developer inline comment stripped");
  CHECK(strcmp(mp->publisher, "Sega") == 0, "publisher");
  CHECK(strcmp(mp->summary, "Plays on your device. No browser needed.") == 0, "folded summary");
  CHECK(strcmp(mp->needs, "A Sonic Advance (USA) ROM (.gba)") == 0, "needs");
  CHECK(strcmp(mp->own_copy_confirm, "I own Sonic Advance") == 0, "ownCopy.confirm");
  CHECK(strcmp(mp->lead, "NahuelGenchi") == 0, "lead");
  CHECK(strcmp(mp->kit, "gba") == 0, "kit");
  CHECK(mp->issue == 146, "issue");
  CHECK(strcmp(mp->preview, "https://preview.example/sonic") == 0, "preview");
  CHECK(mp->fact_count == 1u && strcmp(mp->facts[0].label, "Article") == 0 &&
        strcmp(mp->facts[0].href, "https://nahuelgenchi.com/gaming/onsoku-advance/") == 0, "parsed entry facts");
  CHECK(mp->source_count == 1u && strcmp(mp->sources[0].name, "mGBA window drawing") == 0 &&
        strcmp(mp->sources[0].license, "MPL-2.0") == 0 && strcmp(mp->sources[0].use, "code") == 0, "parsed entry sources");
  CHECK(strstr(mp->body, "Body text kept.") != NULL, "parsed markdown body");
  CHECK(mp->has_glow == 1, "has_glow");
  CHECK(mp->glow_rgba == 0xFFFFD18Fu, "glow RGBA little-endian match");
  CHECK(mp->extra_count == 2u, "parsed 2 extras ignoring screen sub-block");
  CHECK(strcmp(mp->extras[0].name, "Widescreen") == 0, "extra 0 name");
  CHECK(strcmp(mp->extras[0].text, "See more of each act cleanly.") == 0, "extra 0 text");
  CHECK(strcmp(mp->extras[1].name, "Boost Mode") == 0, "extra 1 name");
  CHECK(strcmp(mp->extras[1].text, "Break into an \"even faster\" run.") == 0, "extra 1 escaped quotes");
  CHECK(strcmp(mp->extras[1].needs, "Sonic Advance 2") == 0, "extra 1 needs");
  CHECK(strcmp(mp->extras[0].icon, "aspect-ratio") == 0, "extra 0 icon");
  CHECK(strcmp(mp->extras[1].icon, "speed-fast") == 0, "extra 1 icon after its needs");
  CHECK(strcmp(mp->extras[0].clip, "/media/sonic-widescreen") == 0, "extra 0's own recording");
  CHECK(strcmp(mp->extras[0].still, "/media/sonic-widescreen-still.webp") == 0, "extra 0's own still");
  CHECK(!mp->extras[1].clip[0] && !mp->extras[1].still[0], "extra 1 has no capture of its own");
  CHECK(strcmp(mp->extras[1].needs, "Sonic Advance 2") == 0, "the screen block doesn't swallow the next extra");
  CHECK(mp->controls == (DP_CONTROLS_KEYBOARD | DP_CONTROLS_CONTROLLER | DP_CONTROLS_TOUCH), "controls list");

  /* Single quotes + short hex #RGB glow + literal block */
  const char *sq =
    "---\n"
    "title: 'Ghosts''n Goblins'\n"
    "summary: |\n"
    "  Classic\n"
    "  NES\n"
    "glow: #abc\n"
    "...\n";
  CHECK(dp_entry_parse_text(sq, strlen(sq), mp), "parse single-quote and ... end");
  CHECK(strcmp(mp->title, "Ghosts'n Goblins") == 0, "single quote '' unescape");
  CHECK(strcmp(mp->summary, "Classic NES") == 0, "literal summary collapsed cleanly");
  CHECK(mp->has_glow && mp->glow_rgba == 0xFFCCBBAAu, "3-digit hex #RGB");

  /* Malformed / unclosed / no frontmatter */
  const char *bad1 = "title: missing fences\n";
  const char *bad2 = "---\ntitle: unclosed\n";
  CHECK(!dp_entry_parse_text(bad1, strlen(bad1), mp), "reject missing opening fence");
  CHECK(!dp_entry_parse_text(bad2, strlen(bad2), mp), "reject missing closing fence");
  CHECK(!dp_entry_parse_text("", 0u, mp), "reject empty input");
  free(mp);

  /* Proof shortPercent formatting rules */
  char pct[32];
  dp_proof_format_percent(-1, 0, pct, sizeof pct); CHECK(strcmp(pct, "Not measured yet") == 0, "unmeasured title case");
  dp_proof_format_percent(-1, 1, pct, sizeof pct); CHECK(strcmp(pct, "not measured yet") == 0, "unmeasured lowercase");
  dp_proof_format_percent(0, 0, pct, sizeof pct); CHECK(strcmp(pct, "0%") == 0, "0%");
  dp_proof_format_percent(42, 0, pct, sizeof pct); CHECK(strcmp(pct, "<1%") == 0, "<1%");
  dp_proof_format_percent(9950, 0, pct, sizeof pct); CHECK(strcmp(pct, "99%") == 0, "99% cap below 100");
  dp_proof_format_percent(10000, 0, pct, sizeof pct); CHECK(strcmp(pct, "100%") == 0, "100%");
  CHECK(strcmp(dp_kit_display_name("gba"), "Game Boy Advance kit") == 0, "kit display name");

  /* Traversal protection in dp_catalog_find_entry */
  char out[512];
  CHECK(!dp_catalog_find_entry("../secret", "/tmp/x.so", "/tmp", out, sizeof out), "reject .. traversal");
  CHECK(!dp_catalog_find_entry("sub/game", "/tmp/x.so", "/tmp", out, sizeof out), "reject slash traversal");
  CHECK(!dp_catalog_find_entry("sub\\game", "/tmp/x.so", "/tmp", out, sizeof out), "reject backslash traversal");
}

typedef struct scan_prog_state {
  uint32_t calls;
  uint32_t games_seen;
  uint32_t last_scanned;
  uint32_t last_total;
  int cancel_after_first_game;
  volatile int *cancel_flag;
} scan_prog_state;

static void on_catalog_scan_progress(
  uint32_t scanned,
  uint32_t total,
  const dp_catalog_game *game_opt,
  void *userdata
) {
  scan_prog_state *st = (scan_prog_state *)userdata;
  if (!st) return;
  st->calls++;
  st->last_scanned = scanned;
  st->last_total = total;
  if (game_opt) {
    st->games_seen++;
    if (st->cancel_after_first_game && st->cancel_flag) *st->cancel_flag = 1;
  }
}

static void test_catalog_scan_and_ui(
  const char *mod_dir,
  const char *entries_dir,
  const char *profile_dir
) {
  dp_profile *profp = (dp_profile *)calloc(1u, sizeof *profp);
  CHECK(profp != NULL, "alloc profile");
  char err[256];
  dp_verify_policy vp;
  dp_verify_policy_default(&vp);
  vp.allow_unsigned = 1;
  dp_verify_set_global_policy(&vp);
  CHECK(dp_profile_init(profp, profile_dir, 1, err, sizeof err), "profile init");
  CHECK(dp_profile_load_settings(profp, err, sizeof err), "profile load");

  dp_catalog *catp = (dp_catalog *)calloc(1u, sizeof *catp);
  CHECK(catp != NULL, "alloc catalog");
  dp_catalog_init(catp);
  CHECK(dp_catalog_scan(catp, mod_dir, entries_dir, profp, profp->copies_path), "catalog scan");

  /* Expect 2 valid games sorted alphabetically by title, skipping ABI-mismatch and corrupt .so */
  CHECK(catp->warning_count >= 2u, "skipped ABI-mismatch and corrupt modules recorded as warnings");
  CHECK(catp->count == 2u, "2 valid games discovered");
  CHECK(strcmp(catp->games[0].game_id, "cat-beta") == 0, "game 0 fallback title 'Alpha Runner' sorts first");
  CHECK(catp->games[0].has_entry == 0, "cat-beta has no entry.md -> graceful fallback");
  CHECK(strcmp(catp->games[0].title, "Alpha Runner") == 0, "fallback title from module");

  const dp_catalog_game *sonic = &catp->games[1];
  CHECK(strcmp(sonic->game_id, "cat-sonic") == 0, "game 1 is cat-sonic");
  CHECK(sonic->has_entry == 1, "cat-sonic loaded entry.md");
  CHECK(strcmp(sonic->title, "Zeta Pinned Dreamport") == 0, "entry.md title overrides module title");
  CHECK(strcmp(sonic->platform, "Game Boy Advance") == 0, "entry.md platform");
  CHECK(strcmp(sonic->year, "2001") == 0, "entry.md year");
  CHECK(sonic->has_glow && sonic->glow_rgba == 0xFFFFD18Fu, "entry.md glow applied");

  /* Strict C-only extras rule: entry.md declared JS-only 'JS Magic', module declared ONLY 'palette' & 'boost' */
  CHECK(catp->games[1].extra_count == 2u, "JS-only extras excluded; only 2 C module extras shown");
  CHECK(strcmp(catp->games[1].extras[0].id, "palette") == 0, "C extra 0 is palette");
  CHECK(strcmp(catp->games[1].extras[1].id, "boost") == 0, "C extra 1 is boost");
  CHECK(strcmp(catp->games[1].extras[0].description, "Alt color enriched from entry.") == 0,
        "matching entry.md extra enriches empty C extra description");
  CHECK(catp->games[1].extras[0].available == 1, "palette available");
  CHECK(catp->games[1].extras[1].available == 0, "boost locked without optional bonus copy");

  /* Toggle locked extra -> refused cleanly */
  CHECK(!dp_catalog_toggle_extra(&catp->games[1], 1u, profp, err, sizeof err), "locked extra refused");
  CHECK(strstr(err, "Bonus") != NULL, "locked error names missing optional copy");

  /* Toggle unlocked extra via catalog UI -> persisted in settings.tsv */
  dp_catalog_ui *ui = (dp_catalog_ui *)malloc(sizeof *ui);
  CHECK(ui != NULL, "alloc catalog_ui");
  dp_catalog_ui_init(ui, catp);

  int out_idx = -1;
  /* the row starts with its systems, even with only one: Enter goes into it */
  CHECK(dp_catalog_ui_step_input(ui, catp, profp, DP_UI_ACTIVATE, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "into the system");
  CHECK(ui->in_system_view == 1 && ui->pane == DP_CATALOG_VIEW_ROW, "the system's games show");
  /* Select card 1 (DOWN), open its page (ACTIVATE): it opens on the box to tick, then Play, then extra 0 (palette),
     and pressing an extra switches it */
  CHECK(dp_catalog_ui_step_input(ui, catp, profp, DP_UI_DOWN, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "select zeta");
  CHECK(ui->selected == 1, "selected index 1");
  CHECK(dp_catalog_ui_step_input(ui, catp, profp, DP_UI_ACTIVATE, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "open inspect");
  CHECK(ui->detail_item == 0, "page opens on the box to tick");
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_DOWN, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 1, "down lands on Play");
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_DOWN, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 2 && ui->extra_sel == 0, "focused extra 0");
  CHECK(ui->keyed == 1, "a key shows the ring");
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_ACTIVATE, -1, -1, 0, &out_idx);
  CHECK(catp->games[1].extras[0].enabled == 1, "palette toggled ON in UI");
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 3 && ui->extra_sel == 1, "right picks extra 1");
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_UP, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_UP, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_UP, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, catp, profp, DP_UI_UP, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 0, "up stops at the box to tick");
  CHECK(dp_catalog_ui_step_input(ui, catp, profp, DP_UI_ACTIVATE, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_COPIES,
        "the box to tick opens the copies");
  for (int i = 0; i < 20; i++) dp_catalog_ui_step_input(ui, catp, profp, DP_UI_DOWN, -1, -1, 0, &out_idx);
  CHECK(dp_catalog_ui_step_input(ui, catp, profp, DP_UI_ACTIVATE, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_REPORT,
        "down stops at the last link, Report a problem");

  dp_frame frame;
  dp_catalog_ui_render(ui, catp, &frame);
  CHECK(frame.width == DP_CATALOG_WIDTH && frame.height == DP_CATALOG_HEIGHT && frame.pixels != NULL, "rendered 640x400 frame");

  /* Error notes stay visible longer than routine status notes */
  dp_catalog_ui_set_note(ui, "Menu sounds: On", 0);
  CHECK(ui->note_is_error == 0 && ui->note_ms == 3200u, "info note keeps 3.2s lifetime");
  dp_catalog_ui_set_note(ui, "The game called CreatePauseMenu, which has no code in it yet", 1);
  CHECK(ui->note_is_error == 1 && ui->note_ms == 8000u, "error note uses 8s lifetime");
  dp_catalog_ui_tick(ui, catp, 4000u);
  CHECK(ui->note[0] != '\0' && ui->note_ms == 4000u, "error note stays visible past 4s");
  dp_catalog_ui_tick(ui, catp, 4000u);
  CHECK(ui->note[0] == '\0' && ui->note_ms == 0u, "error note clears after 8s");

  /* Re-scan fresh catalog from disk -> saved palette=1 preference restored */
  dp_catalog *cat2 = (dp_catalog *)calloc(1u, sizeof *cat2);
  dp_profile *prof2 = (dp_profile *)calloc(1u, sizeof *prof2);
  CHECK(cat2 != NULL && prof2 != NULL, "alloc catalog 2 and profile 2");
  dp_catalog_init(cat2);
  CHECK(dp_profile_init(prof2, profile_dir, 0, err, sizeof err), "reload profile");
  CHECK(dp_profile_load_settings(prof2, err, sizeof err), "reload settings");
  CHECK(dp_catalog_scan(cat2, mod_dir, entries_dir, prof2, prof2->copies_path), "rescan");
  CHECK(cat2->games[1].extras[0].enabled == 1, "persisted palette toggle survives rescan");

  /* Record play history, favorite, and a save file for cat-sonic; verify scan populates them + progressive scan & cancel */
  CHECK(dp_profile_record_play(prof2, "cat-sonic", 320u, 1700001234000ULL), "record play history");
  CHECK(dp_profile_set_favorite(prof2, "cat-sonic", 1), "set favorite");
  char *sav_p = (char *)malloc(DP_PROFILE_PATH_MAX);
  CHECK(sav_p != NULL && dp_profile_save_path(prof2, "cat-sonic", sav_p, DP_PROFILE_PATH_MAX), "save path");
  FILE *sf = fopen(sav_p, "wb");
  CHECK(sf != NULL, "create dummy save");
  fwrite("SAVE", 1u, 4u, sf);
  fclose(sf);
  free(sav_p);

  dp_catalog *cat3 = (dp_catalog *)calloc(1u, sizeof *cat3);
  CHECK(cat3 != NULL, "alloc catalog 3");
  dp_catalog_init(cat3);
  const char *dirs[1] = { mod_dir };
  scan_prog_state pst;
  memset(&pst, 0, sizeof pst);
  volatile int cancel_no = 0;
  CHECK(dp_catalog_scan_dirs_ex(cat3, dirs, 1, entries_dir, prof2, prof2->copies_path,
                                &cancel_no, on_catalog_scan_progress, &pst) == 1,
        "progressive scan completes");
  CHECK(pst.calls >= 3u && pst.games_seen == 2u && pst.last_scanned == pst.last_total && pst.last_total >= 2u,
        "progressive callbacks delivered for all scanned modules");
  CHECK(cat3->count == 2u, "2 games from progressive scan");
  CHECK(strcmp(cat3->games[0].game_id, "cat-beta") == 0 &&
        cat3->games[0].launches == 0u && cat3->games[0].favorite == 0 && cat3->games[0].has_save == 0,
        "cat-beta has zero history and no save");
  CHECK(strcmp(cat3->games[1].game_id, "cat-sonic") == 0 &&
        cat3->games[1].last_played_ms == 1700001234000ULL &&
        cat3->games[1].play_time_sec == 320u &&
        cat3->games[1].launches == 1u &&
        cat3->games[1].favorite == 1 &&
        cat3->games[1].has_save == 1,
        "cat-sonic populated history, favorite, and has_save during scan");

  /* Atomic cancellation inside callback stops scan cleanly after first valid game */
  volatile int cancel_mid = 0;
  memset(&pst, 0, sizeof pst);
  pst.cancel_after_first_game = 1;
  pst.cancel_flag = &cancel_mid;
  CHECK(dp_catalog_scan_dirs_ex(cat3, dirs, 1, entries_dir, prof2, prof2->copies_path,
                                &cancel_mid, on_catalog_scan_progress, &pst) == 0,
        "canceled progressive scan returns 0");
  CHECK(cancel_mid == 1 && pst.games_seen == 1u && cat3->count == 1u,
        "cancellation halted scan after first valid game");

  /* Pre-canceled scan aborts immediately */
  volatile int cancel_pre = 1;
  CHECK(dp_catalog_scan_dirs_ex(cat3, dirs, 1, entries_dir, prof2, prof2->copies_path,
                                &cancel_pre, NULL, NULL) == 0,
        "pre-canceled scan returns 0 immediately");
  CHECK(cat3->count == 0u, "pre-canceled scan discovered 0 games");

  dp_catalog_free(cat3);
  free(cat3);

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat2);
  free(cat2);
  free(prof2);
  dp_catalog_free(catp);
  free(catp);
  free(profp);
}

/* The row's rules, as the site's: titles in its order, and a real capture in an entry. */
static void test_row_rules(void) {
  CHECK(dp_catalog_compare_titles("Sonic Advance Dreamport", "Sonic Advance 2 Dreamport") < 0, "a game comes before its sequels");
  CHECK(dp_catalog_compare_titles("Sonic Advance 2 Dreamport", "Sonic Advance 10 Dreamport") < 0, "2 comes before 10");
  CHECK(dp_catalog_compare_titles("mega man", "Mega Man") == 0, "capitals count for nothing");
  CHECK(dp_catalog_compare_titles("Sonic Battle Dreamport", "Sonic Battle") == 0, "the word Dreamport counts for nothing");
  CHECK(dp_catalog_compare_titles("Dreamport", "Dreamport") == 0, "a title of one word stays whole");
  CHECK(dp_catalog_compare_titles("The Sims Dreamport", "Sonic Battle Dreamport") > 0, "T comes after S");

  dp_entry_meta *meta = (dp_entry_meta *)calloc(1u, sizeof *meta);
  CHECK(meta != NULL, "alloc entry");
  const char *with = "---\ntitle: A\nscreen:\n  clip: /media/a\n---\n";
  CHECK(dp_entry_parse_text(with, strlen(with), meta) && meta->has_screen == 1, "an entry with a capture");
  CHECK(strcmp(meta->clip, "/media/a") == 0 && !meta->still[0], "its recording");
  const char *both = "---\ntitle: A\nscreen:\n  clip: /media/b\n  still: /media/b-still.webp\nshare: /media/b.png\n---\n";
  CHECK(dp_entry_parse_text(both, strlen(both), meta) && strcmp(meta->clip, "/media/b") == 0 &&
        strcmp(meta->still, "/media/b-still.webp") == 0, "its recording and still, and nothing after them");
  const char *without = "---\ntitle: A\n---\n";
  CHECK(dp_entry_parse_text(without, strlen(without), meta) && meta->has_screen == 0, "an entry without one");
  free(meta);
}

static void press(dp_catalog_ui *ui, dp_catalog *cat, uint32_t keys) {
  int idx = -1;
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, keys, -1, -1, 0, &idx) == DP_CATALOG_ACT_NONE, "a key in the row");
}

/* A game's proof read from its own folder, and what the row makes of it: `games_dir` holds proof-game, whose C version
 * has 10% of its code ported and whose main version has nothing left to do, and cat-sonic, with a capture and 10%. */
/* a look at the menu, with a moment for the recordings decoded off its thread */
static void tick_off_thread(dp_catalog_ui *ui, dp_catalog *cat) {
  dp_catalog_ui_tick(ui, cat, 16u);
#if defined(_WIN32)
  Sleep(2);
#else
  struct timespec ts = { 0, 2000000L };
  nanosleep(&ts, NULL);
#endif
}

/* how many pixels of the menu a recording changes, drawn with it and then without */
static size_t clip_pixels(dp_catalog_ui *ui, dp_catalog *cat, dp_ui_clip *c) {
  dp_frame frame;
  dp_catalog_ui_render(ui, cat, &frame);
  size_t n = (size_t)frame.width * (size_t)frame.height, changed = 0u;
  uint32_t *with = (uint32_t *)malloc(n * sizeof *with);
  CHECK(with != NULL, "room for the menu's picture");
  memcpy(with, frame.pixels, n * sizeof *with);
  float level = c->level;
  uint32_t scan = c->scan_ms;
  c->level = 0.0f;
  c->scan_ms = 0u;
  dp_catalog_ui_render(ui, cat, &frame);
  for (size_t i = 0u; i < n; i++) changed += with[i] != frame.pixels[i];
  c->level = level;
  c->scan_ms = scan;
  free(with);
  return changed;
}

static void test_proof_and_row(const char *mod_dir, const char *games_dir, const char *profile_dir, const char *media_dir) {
  char path[2048];
  dp_proof proof;
  snprintf(path, sizeof path, "%s/proof-game", games_dir);
  CHECK(dp_proof_read(path, &proof) == 1 && proof.found == 1, "a proof is found");
  CHECK(proof.ported == 1000, "code ported is its C version's, without the function with a stop");
  CHECK(proof.done == 1, "its main version has nothing left to do");
  CHECK(proof.version_count == 2u && strcmp(proof.versions[0].language, "c") == 0 &&
        strcmp(proof.versions[1].language, "js") == 0, "versions ordered C then JavaScript");
  dp_proof_free(&proof);
  snprintf(path, sizeof path, "%s/cat-sonic", games_dir);
  CHECK(dp_proof_read(path, &proof) == 1 && proof.ported == 1000 && proof.done == 0, "a proof with code left to port");
  dp_proof_free(&proof);
  snprintf(path, sizeof path, "%s/no-such-game", games_dir);
  CHECK(dp_proof_read(path, &proof) == 0 && proof.found == 0, "no proof without the copy it is measured on");
  dp_proof_free(&proof);

  dp_profile *profp = (dp_profile *)calloc(1u, sizeof *profp);
  CHECK(profp != NULL, "alloc profile");
  char err[256];
  dp_verify_policy vp;
  dp_verify_policy_default(&vp);
  vp.allow_unsigned = 1;
  dp_verify_set_global_policy(&vp);
  CHECK(dp_profile_init(profp, profile_dir, 1, err, sizeof err), "profile init");
  dp_catalog *catp = (dp_catalog *)calloc(1u, sizeof *catp);
  CHECK(catp != NULL, "alloc catalog");
  dp_catalog_init(catp);
  CHECK(dp_catalog_scan(catp, mod_dir, games_dir, profp, profp->copies_path), "catalog scan");
  CHECK(catp->count == 2u, "2 games");
  const dp_catalog_game *beta = &catp->games[0], *sonic = &catp->games[1];
  CHECK(strcmp(sonic->game_id, "cat-sonic") == 0, "game 1 is cat-sonic");
  CHECK(beta->ported == -1 && beta->is_early == 0 && beta->is_making == 0, "a game with no proof is not early, nor in Make");
  CHECK(sonic->ported == 1000 && sonic->is_early == 1, "under half its code ported, a game is early");
  CHECK(sonic->is_making == 1, "with a capture and code left to port, a game is being made");

  dp_catalog_ui *ui = (dp_catalog_ui *)malloc(sizeof *ui);
  CHECK(ui != NULL, "alloc catalog_ui");
  dp_catalog_ui_init(ui, catp);
  dp_frame frame;

  /* Dreamports: its one system first, then the one game that is not early */
  CHECK(ui->tab_idx == 0 && ui->in_system_view == 0, "the row starts with its systems");
  press(ui, catp, DP_UI_ACTIVATE);
  CHECK(ui->in_system_view == 1 && ui->selected == 0, "into the system, on the game that is not early");
  press(ui, catp, DP_UI_DOWN);
  CHECK(ui->selected == 0, "the early game is not in the row");
  press(ui, catp, DP_UI_BACK);
  CHECK(ui->in_system_view == 0, "Back goes to the systems");

  /* with early ones shown, both are; test Home/End and edge bump sound */
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 1, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  press(ui, catp, DP_UI_ACTIVATE);
  press(ui, catp, DP_UI_END);
  CHECK(ui->selected == 1 && ui->last_sound == DP_UI_SND_MOVE, "End jumps to last game");
  press(ui, catp, DP_UI_RIGHT);
  CHECK(ui->selected == 1 && ui->last_sound == DP_UI_SND_EDGE, "bump at end plays edge sound");
  press(ui, catp, DP_UI_HOME);
  CHECK(ui->selected == 0 && ui->last_sound == DP_UI_SND_MOVE, "Home jumps to first game");
  press(ui, catp, DP_UI_BACK);
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  /* Make: the game being made, early or not, switched with tab keys and directional filter sounds */
  press(ui, catp, DP_UI_TAB_NEXT);
  CHECK(ui->tab_idx == 1 && ui->in_system_view == 0 && ui->last_sound == DP_UI_SND_FILTER_NEXT,
        "DP_UI_TAB_NEXT opens Make with rising filter sound");
  press(ui, catp, DP_UI_ACTIVATE);
  CHECK(ui->in_system_view == 1 && ui->selected == 1, "Make holds the game being made");
  press(ui, catp, DP_UI_UP);
  CHECK(ui->selected == 1, "and no other");
  dp_catalog_ui_render(ui, catp, &frame);
  CHECK(frame.pixels != NULL, "Make draws");
  press(ui, catp, DP_UI_BACK);
  press(ui, catp, DP_UI_TAB_PREV);
  CHECK(ui->tab_idx == 0 && ui->last_sound == DP_UI_SND_FILTER_PREV,
        "DP_UI_TAB_PREV returns to Dreamports with falling filter sound");

  /* the chosen card wakes 150 ms after the row settles on it, its recording fading in over 180 ms with one pass of
     light, and a game's page plays it once its picture has landed (wakeRow(), play(), startShow() in the site's first launcher) */
  if (media_dir) {
    dp_catalog_set_media_dir(catp, media_dir);
    snprintf(catp->games[0].clip, sizeof catp->games[0].clip, "%s", "sonic-advance-2-dreamport");
    dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
    dp_catalog_ui_tick(ui, catp, 16u); /* the menu's first look, on the systems: nothing to wake */
    CHECK(!ui->clip_now.video && ui->clip_want_game < 0, "a system's card has no recording");
    press(ui, catp, DP_UI_ACTIVATE);
    CHECK(ui->in_system_view == 1 && ui->selected == 0, "into the system, on the game with a recording");
    int t = 0;
    while (!ui->clip_now.video && t < 1000) {
      dp_catalog_ui_tick(ui, catp, 16u);
      t += 16;
    }
    CHECK(ui->clip_now.video && t >= 144 && t <= 176, "it wakes 150 ms after the row settles");
    CHECK(ui->clip_now.awake && ui->clip_now.scan_ms && ui->clip_now.level < 0.2f, "fading in, with its light");
    for (int i = 0; i < 12; i++) dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(ui->clip_now.level >= 1.0f && dp_video_current(ui->clip_now.video) >= 10, "shown in 180 ms, and playing");
    dp_catalog_ui_render(ui, catp, &frame);
    CHECK(frame.pixels != NULL && ui->clip_now.rgba_frame >= 10, "its frame drawn on the card");

    /* its page: the row's recording flies with the picture, and the page's wakes over it once it lands */
    press(ui, catp, DP_UI_ACTIVATE);
    CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT, "the game's page opens");
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(ui->clip_held.video && ui->clip_held.level >= 1.0f && !ui->clip_held.page, "the row's recording goes along");
    CHECK(ui->clip_now.video && ui->clip_now.page && !ui->clip_now.awake, "the page's starts unseen");
    t = 16;
    while (!ui->clip_now.awake && t < 2000) {
      dp_catalog_ui_tick(ui, catp, 16u);
      t += 16;
    }
    CHECK(ui->clip_now.awake && ui->clip_now.scan_ms && t >= 560 && t <= 592, "and wakes, with its light, as the picture lands");
    CHECK(ui->clip_held.video && ui->clip_held.frozen, "the row's stays under it, stopped");
    for (int i = 0; i < 16; i++) dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_held.video && ui->clip_now.level >= 1.0f, "and goes once the page's has covered it");
    dp_catalog_ui_render(ui, catp, &frame);
    CHECK(frame.pixels != NULL, "the page draws its recording");

    /* closing: the page's leaves in 70 ms, and the card wakes again once the row is back */
    press(ui, catp, DP_UI_BACK);
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_now.video && ui->clip_old.video && ui->clip_old.page && !ui->clip_old.awake, "the page's fades out");
    for (int i = 0; i < 5; i++) dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_old.video || ui->clip_old.level <= 0.0f, "in 70 ms");
    t = 0;
    while (!ui->clip_now.video && t < 3000) {
      dp_catalog_ui_tick(ui, catp, 16u);
      t += 16;
    }
    CHECK(ui->clip_now.video && !ui->clip_now.page && ui->clip_now.scan_ms, "the card wakes again in the row");

    /* calm motion keeps the stills */
    dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_now.video && ui->clip_old.video && !ui->clip_old.awake, "calm: the recording fades out");
    for (int i = 0; i < 40; i++) dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_now.video && !ui->clip_old.video, "and nothing wakes");

    /* a recording this launcher doesn't play leaves the still, and isn't tried again and again */
    dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
    snprintf(catp->games[0].clip, sizeof catp->games[0].clip, "%s", "no-such-recording");
    for (int i = 0; i < 40; i++) dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_now.video && ui->clip_wait_ms == 0xFFFFFFFFu, "a missing recording leaves the still");
    press(ui, catp, DP_UI_BACK);
    dp_catalog_ui_clips_off(ui);

    /* decoded off the menu's thread, as a window has it, a recording shows and goes on to the page the same way */
    dp_catalog_ui_set_async_video(ui, 1);
    snprintf(catp->games[0].clip, sizeof catp->games[0].clip, "%s", "sonic-advance-2-dreamport");
    press(ui, catp, DP_UI_ACTIVATE);
    CHECK(ui->in_system_view == 1 && ui->selected == 0, "back in the system, with recordings decoded off the thread");
    for (int i = 0; i < 5000 && ui->clip_now.level < 1.0f; i++) tick_off_thread(ui, catp);
    CHECK(ui->clip_now.async_video && !ui->clip_now.video && ui->clip_now.level >= 1.0f, "it wakes once its first frame is ready");
    CHECK(clip_pixels(ui, catp, &ui->clip_now) > 1000u, "and it's drawn on the card");
    press(ui, catp, DP_UI_ACTIVATE);
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(ui->clip_held.async_video && ui->clip_held.level >= 1.0f, "the row's goes along to the page");
    CHECK(clip_pixels(ui, catp, &ui->clip_held) > 1000u, "drawn on the picture that flies there");
    for (int i = 0; i < 5000 && !ui->clip_held.frozen; i++) tick_off_thread(ui, catp);
    CHECK(ui->clip_held.frozen, "the row's stops as the picture lands");
    int stopped_at = ui->clip_held.rgba_frame;
    for (int i = 0; i < 5000 && !ui->clip_now.awake; i++) {
      tick_off_thread(ui, catp);
      CHECK(!ui->clip_held.async_video || ui->clip_held.rgba_frame == stopped_at, "on the frame it had");
    }
    CHECK(ui->clip_now.awake, "and the page's wakes");
    for (int i = 0; i < 16; i++) tick_off_thread(ui, catp);
    CHECK(!ui->clip_held.async_video && ui->clip_now.level >= 1.0f, "which covers it");
    CHECK(clip_pixels(ui, catp, &ui->clip_now) > 1000u, "and it's drawn on the page");
    press(ui, catp, DP_UI_BACK);
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(!ui->clip_now.async_video && ui->clip_old.async_video && !ui->clip_old.awake, "closing the page, it fades out");

    /* one that can't be played is found out off the thread too: tried once, it leaves the still */
    for (int i = 0; i < 5000 && ui->clip_now.level < 1.0f; i++) tick_off_thread(ui, catp);
    CHECK(ui->clip_now.async_video && !ui->clip_now.page, "the card wakes again");
    snprintf(catp->games[0].clip, sizeof catp->games[0].clip, "%s", "no-such-recording");
    press(ui, catp, DP_UI_ACTIVATE);
    dp_catalog_ui_tick(ui, catp, 16u);
    CHECK(ui->clip_held.async_video && ui->clip_now.page, "a page whose recording is missing opens with the row's");
    for (int i = 0; i < 5000 && ui->clip_now.async_video; i++) tick_off_thread(ui, catp);
    CHECK(!ui->clip_now.async_video && !ui->clip_held.async_video, "which goes once the page's turns out missing");
    for (int i = 0; i < 60; i++) {
      tick_off_thread(ui, catp);
      CHECK(!ui->clip_now.async_video && ui->clip_wait_ms == 0xFFFFFFFFu, "and it isn't tried again and again");
    }
    press(ui, catp, DP_UI_BACK);
    dp_catalog_ui_clips_off(ui);
    dp_catalog_ui_set_async_video(ui, 0);
    while (ui->page_phase != 0) dp_catalog_ui_tick(ui, catp, 16u);
    press(ui, catp, DP_UI_BACK);
    dp_catalog_ui_clips_off(ui);
    catp->games[0].clip[0] = '\0';
  }

  /* with every Dreamport early and left out, the row is one empty place */
  catp->games[0].is_early = 1;
  press(ui, catp, DP_UI_ACTIVATE);
  CHECK(ui->in_system_view == 0 && ui->pane == DP_CATALOG_VIEW_ROW && ui->last_sound == DP_UI_SND_EMPTY,
        "an empty row has nothing to go into and plays empty sound");
  dp_catalog_ui_render(ui, catp, &frame);
  CHECK(frame.pixels != NULL, "an empty row draws");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(catp);
  free(catp);
  free(profp);
}

static void test_catalog_ux_improvements(void) {
  dp_catalog *cat = (dp_catalog *)calloc(1u, sizeof *cat);
  dp_catalog_ui *ui = (dp_catalog_ui *)calloc(1u, sizeof *ui);
  CHECK(cat != NULL && ui != NULL, "alloc ux test catalog and ui");
  dp_catalog_init(cat);

  cat->count = 2u;
  cat->games = (dp_catalog_game *)calloc(2u, sizeof(dp_catalog_game));
  CHECK(cat->games != NULL, "alloc 2 synthetic games");

  /* Game 0: accented title, distinct publisher & extras, 2 versions, ready copy */
  dp_catalog_game *g0 = &cat->games[0];
  snprintf(g0->game_id, sizeof g0->game_id, "cafe-racer");
  snprintf(g0->title, sizeof g0->title, "Caf\xC3\xA9 Racer Dreamport");
  snprintf(g0->console_id, sizeof g0->console_id, "gba");
  snprintf(g0->platform, sizeof g0->platform, "Game Boy Advance");
  snprintf(g0->year, sizeof g0->year, "2003");
  snprintf(g0->publisher, sizeof g0->publisher, "Solstice Interactive");
  snprintf(g0->lead, sizeof g0->lead, "NahuelGenchi");
  snprintf(g0->module_path, sizeof g0->module_path, "/fake/cafe.so");
  g0->copies_ready = 1;
  g0->ported = 8000;
  g0->gameplay = 6000;
  g0->has_proof = 1;
  g0->extra_count = 3u;
  snprintf(g0->extras[0].id, sizeof g0->extras[0].id, "wide");
  snprintf(g0->extras[0].name, sizeof g0->extras[0].name, "Widescreen");
  snprintf(g0->extras[0].still, sizeof g0->extras[0].still, "wide-still");
  g0->extras[0].available = 1;
  g0->extras[0].enabled = 1;
  snprintf(g0->extras[1].id, sizeof g0->extras[1].id, "turbo");
  snprintf(g0->extras[1].name, sizeof g0->extras[1].name, "Turbo Boost");
  snprintf(g0->extras[1].still, sizeof g0->extras[1].still, "turbo-still");
  g0->extras[1].available = 1;
  snprintf(g0->extras[2].id, sizeof g0->extras[2].id, "bonus");
  snprintf(g0->extras[2].name, sizeof g0->extras[2].name, "Bonus Pack");
  g0->extras[2].available = 0;
  g0->version_count = 2u;
  snprintf(g0->versions[0].language, sizeof g0->versions[0].language, "c");
  snprintf(g0->versions[0].label, sizeof g0->versions[0].label, "C");
  g0->versions[0].ported = 8000;
  g0->versions[0].gameplay = 6000;
  snprintf(g0->versions[1].language, sizeof g0->versions[1].language, "js");
  snprintf(g0->versions[1].label, sizeof g0->versions[1].label, "JavaScript");
  g0->versions[1].ported = 7000;
  g0->versions[1].gameplay = 5000;

  /* Game 1: second console */
  dp_catalog_game *g1 = &cat->games[1];
  snprintf(g1->game_id, sizeof g1->game_id, "star-voyager");
  snprintf(g1->title, sizeof g1->title, "Star Voyager Dreamport");
  snprintf(g1->console_id, sizeof g1->console_id, "snes");
  snprintf(g1->platform, sizeof g1->platform, "Super Nintendo");
  snprintf(g1->publisher, sizeof g1->publisher, "Nebula Works");
  snprintf(g1->module_path, sizeof g1->module_path, "/fake/star.so");
  g1->ported = 9000;
  g1->extra_count = 1u;
  snprintf(g1->extras[0].id, sizeof g1->extras[0].id, "synth");
  snprintf(g1->extras[0].name, sizeof g1->extras[0].name, "Orchestral Audio");
  g1->extras[0].available = 1;

  dp_catalog_ui_init(ui, cat);
  dp_catalog_ui_set_size(ui, 1280, 760);
  dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);

  /* 1. UTF-8 multi-byte text input, UTF-8 backspace, publisher & extra search, no swap_phase */
  int out_idx = -1;
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &out_idx);
  CHECK(ui->search_active == 1 && ui->search_in_results == 0, "search opened");
  dp_catalog_ui_handle_text(ui, cat, "Caf\xC3\xA9", 0);
  CHECK(strcmp(ui->search_query, "Caf\xC3\xA9") == 0, "UTF-8 bytes stored cleanly");
  dp_catalog_ui_tick(ui, cat, 16u);
  CHECK(ui->swap_phase == 0, "typing first search char does not trigger 620ms swap_phase");
  char sel_id[64];
  int slots = 0;
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, NULL, 0u, sel_id, sizeof sel_id, &slots);
  CHECK(slots == 1 && strcmp(sel_id, "cafe-racer") == 0, "UTF-8 search matches accented title");

  dp_catalog_ui_handle_text(ui, cat, NULL, 1);
  CHECK(strcmp(ui->search_query, "Caf") == 0, "backspace leaves clean ASCII prefix without orphaned UTF-8 lead byte");

  /* Clear and test publisher + extra name search */
  dp_catalog_ui_handle_text(ui, cat, NULL, 1);
  dp_catalog_ui_handle_text(ui, cat, NULL, 1);
  dp_catalog_ui_handle_text(ui, cat, NULL, 1);
  CHECK(ui->search_query[0] == '\0', "search cleared");
  dp_catalog_ui_handle_text(ui, cat, "nebula", 0);
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, NULL, 0u, sel_id, sizeof sel_id, &slots);
  CHECK(slots == 1 && strcmp(sel_id, "star-voyager") == 0, "search matches publisher");

  ui->search_query[0] = '\0';
  dp_catalog_ui_handle_text(ui, cat, "turbo boost", 0);
  dp_catalog_ui_describe_row(ui, cat, NULL, 0u, NULL, 0u, sel_id, sizeof sel_id, &slots);
  CHECK(slots == 1 && strcmp(sel_id, "cafe-racer") == 0, "search matches multi-word extra name");

  /* 2. Gamepad catch-all guard while search input is focused */
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_PAD);
  ui->tab_idx = 0;
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "pad left guarded");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_TAB_NEXT, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "pad tab guarded");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SETTINGS, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "pad start guarded");
  CHECK(dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ABOUT, -1, -1, 0, &out_idx) == DP_CATALOG_ACT_NONE, "pad Y guarded");
  CHECK(ui->tab_idx == 0 && ui->search_active == 1 && ui->search_in_results == 0, "gamepad inputs never leak behind search");

  /* Unmatched search close restores pre-search systems view */
  ui->search_query[0] = '\0';
  dp_catalog_ui_handle_text(ui, cat, "zzz-none", 0);
  dp_frame f;
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_PS);
  dp_catalog_ui_render(ui, cat, &f);
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_NINTENDO);
  dp_catalog_ui_render(ui, cat, &f);
  dp_ui_set_pad_style(DP_UI_PAD_STYLE_XBOX);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &out_idx);
  CHECK(ui->search_active == 0 && ui->in_system_view == 0, "closing unmatched search restores pre-search systems level");

  /* 3. 2D Inspect navigation on INS_WIDE (1280x760) */
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_KEYS);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &out_idx); /* enter GBA */
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &out_idx); /* open Cafe Racer inspect */
  CHECK(ui->pane == DP_CATALOG_VIEW_INSPECT && ui->detail_item == 1, "ready game starts on Play (left col)");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_UP, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 0, "Up on Play lands on Own checkbox");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 1, "Down returns to Play");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 2 && ui->extra_sel == 0, "Right jumps from left column to Extras");
  dp_catalog_ui_tick(ui, cat, 16u);
  CHECK(ui->clip_page_extra == 0, "clips_tick tracks initial extra 0");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 3 && ui->extra_sel == 1, "Right steps horizontally inside Extras");
  dp_catalog_ui_tick(ui, cat, 16u);
  CHECK(strcmp(ui->clip_still_name, "turbo-still") == 0,
        "clips_tick updates still extra even when clip strings are empty");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &out_idx);
  dp_catalog_ui_tick(ui, cat, 16u);
  CHECK(strcmp(ui->clip_still_name, "wide-still") == 0,
        "clips_tick updates still back to extra 0 when both clip strings are empty");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 5, "Down exits 3-item single-row Extras cleanly to first link");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_LEFT, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 1, "Left from right column jumps back to Play");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 5, "Right returns to remembered right-column stop");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 1, "Tab swaps back to left column");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_NEXT_PANE, -1, -1, 0, &out_idx);
  CHECK(ui->detail_item == 5, "Tab swaps back to remembered right-column stop");

  /* Step down to Language row (3 links + GP toggle + Built toggle = 5 steps) -> Right switches to JavaScript, Down exits cleanly to Lead */
  for (int i = 0; i < 5; i++) dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_RIGHT, -1, -1, 0, &out_idx);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &out_idx);
  CHECK(ui->ins_lang_idx == 1, "Right+Activate in Language row switches to JavaScript");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_DOWN, -1, -1, 0, &out_idx);
  int lead_act = dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_ACTIVATE, -1, -1, 0, &out_idx);
  CHECK(lead_act == DP_CATALOG_ACT_OPEN_URL && strstr(ui->open_url, "NahuelGenchi") != NULL,
        "Down exits Language row cleanly to Credits lead link");

  /* Settle inspect transition and confirm page_a/page_s freed + is_animating settles to 0 */
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(dp_catalog_ui_is_animating(ui) == 1, "animating while inspect transition is active");
  for (int i = 0; i < 80; i++) dp_catalog_ui_tick(ui, cat, 32u);
  CHECK(ui->page_phase == 0 && ui->page_a == NULL && ui->page_s == NULL, "page_a and page_s freed once settled");
  dp_catalog_ui_set_look(ui, DP_MOTION_CALM, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  for (int i = 0; i < 20; i++) dp_catalog_ui_tick(ui, cat, 100u);
  CHECK(dp_catalog_ui_is_animating(ui) == 0, "is_animating settles to 0 when static");

  /* 4. Narrow/compact viewport renders cleanly (320x320, 380x400) across row, search, touch, and inspect */
  dp_catalog_ui_set_size(ui, 320, 320);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.width == 320 && f.height == 320 && f.pixels != NULL, "320x320 inspect renders");
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_BACK, -1, -1, 0, &out_idx);
  dp_catalog_ui_render(ui, cat, &f);
  dp_catalog_ui_step_input(ui, cat, NULL, DP_UI_SEARCH, -1, -1, 0, &out_idx);
  dp_catalog_ui_handle_text(ui, cat, "cafe", 0);
  dp_catalog_ui_render(ui, cat, &f);
  dp_catalog_ui_set_input_mode(ui, DP_UI_INPUT_TOUCH);
  dp_catalog_ui_set_size(ui, 380, 400);
  dp_catalog_ui_render(ui, cat, &f);
  CHECK(f.width == 380 && f.height == 400 && f.pixels != NULL, "380x400 touch search renders");

  dp_catalog_ui_free(ui);
  free(ui);
  dp_catalog_free(cat);
  free(cat);

  /* 5. Dynamic vis_list lifts the old 256-game cap */
  dp_catalog *big = (dp_catalog *)calloc(1u, sizeof *big);
  dp_catalog_ui *bui = (dp_catalog_ui *)calloc(1u, sizeof *bui);
  CHECK(big != NULL && bui != NULL, "alloc >256 catalog");
  dp_catalog_init(big);
  big->count = 270u;
  big->games = (dp_catalog_game *)calloc(270u, sizeof(dp_catalog_game));
  CHECK(big->games != NULL, "alloc 270 games");
  for (uint32_t i = 0u; i < 270u; i++) {
    snprintf(big->games[i].game_id, sizeof big->games[i].game_id, "game-%03u", i);
    snprintf(big->games[i].title, sizeof big->games[i].title, "Game %03u Dreamport", i);
    snprintf(big->games[i].console_id, sizeof big->games[i].console_id, "gba");
    snprintf(big->games[i].platform, sizeof big->games[i].platform, "Game Boy Advance");
    big->games[i].ported = 10000;
  }
  dp_catalog_ui_init(bui, big);
  dp_catalog_ui_step_input(bui, big, NULL, DP_UI_ACTIVATE, -1, -1, 0, &out_idx);
  dp_catalog_ui_describe_row(bui, big, NULL, 0u, NULL, 0u, sel_id, sizeof sel_id, &slots);
  CHECK(slots == 270, "vis_list handles >256 games cleanly");
  dp_catalog_ui_step_input(bui, big, NULL, DP_UI_END, -1, -1, 0, &out_idx);
  CHECK(bui->selected == 269, "End selects game 269 beyond 256 cap");
  dp_catalog_ui_render(bui, big, &f);
  CHECK(f.pixels != NULL, ">256 game row renders");

  dp_catalog_ui_free(bui);
  free(bui);
  dp_catalog_free(big);
  free(big);
}

int main(int argc, char **argv) {
  test_entry_parser();
  test_row_rules();
  test_catalog_ux_improvements();
  if (argc >= 5 && strcmp(argv[1], "--proof") == 0) {
    test_proof_and_row(argv[2], argv[3], argv[4], argc >= 6 ? argv[5] : NULL);
  }

  if (argc >= 5 && strcmp(argv[1], "--scan") == 0) {
    test_catalog_scan_and_ui(argv[2], argv[3], argv[4]);
  }
  printf("catalog tests passed\n");
  return 0;
}
