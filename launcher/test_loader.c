/*
 * Headless test loader for Dreamports game shared-library modules.
 *
 * SPDX-License-Identifier: MIT
 */

#include "loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(FILE *out, uint32_t v) {
  uint8_t b[4] = { (uint8_t)(v & 0xFFu), (uint8_t)((v >> 8) & 0xFFu), (uint8_t)((v >> 16) & 0xFFu), (uint8_t)(v >> 24) };
  fwrite(b, 1, 4, out);
}

static void put_pixels(FILE *out, const dp_frame *frame) {
  int stride = frame->stride_pixels > 0 ? frame->stride_pixels : frame->width;
  for (int y = 0; y < frame->height; y++) {
    const uint32_t *row = frame->pixels + (size_t)y * (size_t)stride;
    for (int x = 0; x < frame->width; x++) put32(out, row[x]);
  }
}

static long long floor_of(double v) {
  long long n = (long long)v;
  return (double)n > v ? n - 1 : n;
}

static int parse_kv(const char *arg, char *key, size_t key_size, char *val, size_t val_size) {
  const char *eq = strchr(arg, '=');
  if (!eq || eq == arg) return 0;
  size_t klen = (size_t)(eq - arg);
  size_t vlen = strlen(eq + 1);
  if (klen >= key_size || vlen >= val_size) return 0;
  memcpy(key, arg, klen);
  key[klen] = '\0';
  memcpy(val, eq + 1, vlen + 1);
  return 1;
}

static int cmd_rumble(const char *lib) {
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(lib, &mod, err, sizeof err)) {
    fprintf(stderr, "load failed: %s\n", err);
    return 1;
  }
  if (!mod.rumble_fn) {
    printf("rumble=none\n");
  } else {
    uint8_t small = 0, large = 0;
    int has = mod.rumble_fn(&small, &large);
    printf("rumble=%d:%u:%u\n", has ? 1 : 0, (unsigned)small, (unsigned)large);
  }
  dp_loader_close(&mod);
  return 0;
}

static int cmd_refuse(const char *lib) {
  dp_loaded_module mod;
  char err[512];
  if (dp_loader_open(lib, &mod, err, sizeof err)) {
    dp_loader_close(&mod);
    fprintf(stderr, "expected module refusal, but %s loaded cleanly\n", lib);
    return 1;
  }
  printf("refused: %s\n", err);
  return 0;
}

static int cmd_inspect(int argc, char **argv) {
  const char *lib = argv[2];
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(lib, &mod, err, sizeof err)) {
    fprintf(stderr, "load failed: %s\n", err);
    return 1;
  }
  const dp_module_api *api = mod.api;
  const dp_module_info *info = api->info();
  printf("abi=%u\n", (unsigned)mod.module_abi_version);
  printf("game_id=%s\n", info->game_id ? info->game_id : "");
  printf("title=%s\n", info->title ? info->title : "");
  printf("console_id=%s\n", info->console_id ? info->console_id : "");
  printf("console_name=%s\n", info->console_name ? info->console_name : "");
  printf("build_way=%s\n", info->build_way ? info->build_way : "");
  printf("screen=%dx%d\n", info->screen_width, info->screen_height);
  printf("frame=%u/%u\n", (unsigned)info->frame_ticks, (unsigned)info->frame_clock);
  printf("sound_rate=%.6f\n", info->sound_rate);
  printf("has_touch=%d\n", info->has_touch);
  printf("uses_disc=%d\n", info->uses_disc);
  printf("button_count=%u\n", (unsigned)info->button_count);
  printf("copy_count=%u\n", (unsigned)info->copy_count);
  for (uint32_t i = 0; i < info->copy_count; i++) {
    const dp_copy_slot *c = &info->copies[i];
    const char *sha1 = c->version_count && c->versions[0].sha1 ? c->versions[0].sha1 : "";
    printf("copy=%s:%d:%d:%u:%s\n", c->id, c->required, (int)c->kind, (unsigned)c->version_count, sha1);
  }
  printf("extra_count=%u\n", (unsigned)info->extra_count);
  for (uint32_t i = 0; i < info->extra_count; i++) {
    const dp_extra_desc *e = &info->extras[i];
    printf(
      "extra=%s:%s:%d:%d:%d\n",
      e->id, e->needs_copy ? e->needs_copy : "", e->default_on,
      api->extra_available(e->id), api->extra_get(e->id)
    );
  }
  printf("achievement_count=%u\n", (unsigned)info->achievement_count);
  for (uint32_t i = 0; i < info->achievement_count; i++) {
    const dp_achievement_desc *a = &info->achievements[i];
    printf("achievement=%s:%d:%s\n", a->id ? a->id : "", a->beaten, a->title ? a->title : "");
  }
  for (int i = 3; i < argc; i++) {
    if (strcmp(argv[i], "--attach") == 0 && i + 1 < argc) {
      char slot[128], path[4096];
      if (!parse_kv(argv[++i], slot, sizeof slot, path, sizeof path)) {
        dp_loader_close(&mod);
        fprintf(stderr, "bad --attach argument\n");
        return 2;
      }
      api->clear_error();
      int ok = api->attach_copy(slot, path);
      const char *msg = api->last_error();
      printf("attach=%s:%d:%d:%s\n", slot, ok, api->copy_attached(slot), msg ? msg : "");
    } else if (strcmp(argv[i], "--toggle") == 0 && i + 1 < argc) {
      char id[128], val[32];
      if (!parse_kv(argv[++i], id, sizeof id, val, sizeof val)) {
        dp_loader_close(&mod);
        fprintf(stderr, "bad --toggle argument\n");
        return 2;
      }
      api->clear_error();
      int en = atoi(val) != 0;
      int ok = api->extra_set(id, en);
      const char *msg = api->last_error();
      printf("toggle=%s:%d:%d:%d:%s\n", id, ok, api->extra_available(id), api->extra_get(id), msg ? msg : "");
    } else {
      dp_loader_close(&mod);
      fprintf(stderr, "unknown option: %s\n", argv[i]);
      return 2;
    }
  }
  dp_loader_close(&mod);
  return 0;
}

typedef struct line_input {
  uint32_t buttons;
  int32_t touch_x;
  int32_t touch_y;
  int touch_down;
} line_input;

static int next_input(FILE *f, line_input *out) {
  char line[256];
  while (fgets(line, sizeof line, f)) {
    unsigned long held = 0;
    int x = 0, y = 0;
    int n = sscanf(line, "%lu %d %d", &held, &x, &y);
    if (n < 1) continue;
    out->buttons = (uint32_t)held;
    out->touch_x = (int32_t)x;
    out->touch_y = (int32_t)y;
    out->touch_down = n == 3 ? 1 : 0;
    return 1;
  }
  return 0;
}

static int cmd_run(int argc, char **argv) {
  if (argc < 8) {
    fprintf(stderr, "usage: %s --run <lib> <copy> <buttons> <frames.out> <start_point> <sound.out> [--save <path>] [--optional <slot>=<path>] [--extra <id>=<0|1>]\n", argv[0]);
    return 2;
  }
  const char *lib = argv[2];
  const char *copy_path = argv[3];
  const char *buttons_path = argv[4];
  const char *frames_path = argv[5];
  const char *start_point = argv[6];
  const char *sound_path = argv[7];
  const char *save_override = NULL;

  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(lib, &mod, err, sizeof err)) {
    fprintf(stderr, "load failed: %s\n", err);
    return 1;
  }
  const dp_module_api *api = mod.api;
  const dp_module_info *info = api->info();

  for (int i = 8; i < argc; i++) {
    if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
      save_override = argv[++i];
    } else if (strcmp(argv[i], "--optional") == 0 && i + 1 < argc) {
      char slot[128], path[4096];
      if (!parse_kv(argv[++i], slot, sizeof slot, path, sizeof path) || !api->attach_copy(slot, path)) {
        fprintf(stderr, "optional copy failed: %s\n", api->last_error() ? api->last_error() : "bad argument");
        dp_loader_close(&mod);
        return 1;
      }
    } else if (strcmp(argv[i], "--extra") == 0 && i + 1 < argc) {
      char id[128], val[32];
      if (!parse_kv(argv[++i], id, sizeof id, val, sizeof val) || !api->extra_set(id, atoi(val) != 0)) {
        fprintf(stderr, "extra toggle failed: %s\n", api->last_error() ? api->last_error() : "bad argument");
        dp_loader_close(&mod);
        return 1;
      }
    } else {
      fprintf(stderr, "unknown option: %s\n", argv[i]);
      dp_loader_close(&mod);
      return 2;
    }
  }

  char default_save[4096];
  if (!save_override) {
    if (snprintf(default_save, sizeof default_save, "%s.sav", frames_path) >= (int)sizeof default_save) {
      dp_loader_close(&mod);
      fprintf(stderr, "save path too long\n");
      return 1;
    }
    save_override = default_save;
  }
  if (!api->set_save_path(save_override)) {
    fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "bad save path");
    dp_loader_close(&mod);
    return 1;
  }

  const char *main_slot = info->copy_count && info->copies[0].id ? info->copies[0].id : "main";
  if (!api->attach_copy(main_slot, copy_path)) {
    fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "copy attach failed");
    dp_loader_close(&mod);
    return 1;
  }
  api->set_start_point(start_point);
  if (info->console_id && strcmp(info->console_id, "gba") == 0) api->sound_set_rate(65536, 1);

  if (!api->start() || api->stopped()) {
    fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "start failed");
    dp_loader_close(&mod);
    return 1;
  }

  FILE *buttons = fopen(buttons_path, "r");
  FILE *frames_out = fopen(frames_path, "wb");
  FILE *sound_out = sound_path && sound_path[0] ? fopen(sound_path, "wb") : NULL;
  if (!buttons || !frames_out || (sound_path && sound_path[0] && !sound_out)) {
    if (buttons) fclose(buttons);
    if (frames_out) fclose(frames_out);
    if (sound_out) fclose(sound_out);
    dp_loader_close(&mod);
    fprintf(stderr, "can't open run I/O files\n");
    return 1;
  }

  const double step_samples = info->sound_rate * ((double)info->frame_ticks / (double)info->frame_clock);
  long long played = 0;
  float *left = NULL, *right = NULL;
  int sample_room = 0;
  line_input cur, nxt;
  int more = next_input(buttons, &cur);
  int exit_code = 0;

  while (more) {
    more = next_input(buttons, &nxt);
    dp_input in;
    memset(&in, 0, sizeof in);
    in.buttons = cur.buttons;
    in.next_buttons = more ? nxt.buttons : 0u;
    in.has_next_buttons = more ? 1 : 0;
    in.touch_x = cur.touch_x;
    in.touch_y = cur.touch_y;
    in.touch_down = cur.touch_down;
    cur = nxt;

    if (!api->step(&in) || api->stopped()) {
      fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "step failed");
      exit_code = 1;
      break;
    }
    dp_frame frame;
    if (!api->draw(&frame) || api->stopped()) {
      fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "draw failed");
      exit_code = 1;
      break;
    }
    put32(frames_out, (uint32_t)frame.width);
    put32(frames_out, (uint32_t)frame.height);
    put_pixels(frames_out, &frame);

    if (sound_out) {
      int count = (int)(floor_of((double)(played + 1) * step_samples) - floor_of((double)played * step_samples));
      played++;
      if (count > sample_room) {
        free(left);
        free(right);
        sample_room = count;
        left = (float *)calloc((size_t)sample_room, sizeof(float));
        right = (float *)calloc((size_t)sample_room, sizeof(float));
        if (!left || !right) {
          exit_code = 1;
          break;
        }
      }
      if (!api->sound_render(left, right, count) || api->stopped()) {
        fprintf(stderr, "%s\n", api->last_error() ? api->last_error() : "sound failed");
        exit_code = 1;
        break;
      }
      for (int i = 0; i < count; i++) {
        int l = (int)floor_of((double)left[i] * 512.0 + 0.5);
        int r = (int)floor_of((double)right[i] * 512.0 + 0.5);
        uint8_t b[4] = {
          (uint8_t)(l & 0xFF), (uint8_t)((l >> 8) & 0xFF),
          (uint8_t)(r & 0xFF), (uint8_t)((r >> 8) & 0xFF)
        };
        fwrite(b, 1, 4, sound_out);
      }
    }
  }

  free(left);
  free(right);
  fclose(buttons);
  fclose(frames_out);
  if (sound_out) fclose(sound_out);

  if (exit_code == 0 && api->last_error()) {
    fprintf(stderr, "%s\n", api->last_error());
    exit_code = 1;
  }
  if (exit_code == 0) printf("saves=%u failed=%u\n", (unsigned)api->saves_written(), (unsigned)api->saves_failed());
  dp_loader_close(&mod);
  return exit_code;
}

int main(int argc, char **argv) {
  int allow_unsigned = 0;
  int out_argc = 1;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--allow-unsigned") == 0) {
      allow_unsigned = 1;
    } else {
      argv[out_argc++] = argv[i];
    }
  }
  argc = out_argc;

  dp_verify_policy vp;
  dp_verify_policy_default(&vp);
  vp.allow_unsigned = allow_unsigned;
  dp_verify_set_global_policy(&vp);

  if (argc >= 3 && strcmp(argv[1], "--refuse") == 0) return cmd_refuse(argv[2]);
  if (argc >= 3 && strcmp(argv[1], "--rumble") == 0) return cmd_rumble(argv[2]);
  if (argc >= 3 && strcmp(argv[1], "--inspect") == 0) return cmd_inspect(argc, argv);
  if (argc >= 2 && strcmp(argv[1], "--run") == 0) return cmd_run(argc, argv);
  fprintf(stderr, "usage: %s [--allow-unsigned] (--refuse <lib> | --rumble <lib> | --inspect <lib> [...] | --run <lib> ...)\n", argc > 0 ? argv[0] : "test_loader");
  return 2;
}
