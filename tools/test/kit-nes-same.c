// A seeded random exercise of the NES kit in C (kit/nes/c/): writes every PPU and APU register at random
// times in each frame, changes mirroring, sprites, clipping, greyscale and emphasis, reads status registers,
// waits for lines and sprite 0, and prints a hash of each frame's pictures, sound samples, status and timing.
// The test (kit-nes-same.test.mjs) holds the printed hashes to those of the kit before its speed changes and
// also exercises the PSP's integer double path (DP_APU_FAST_DOUBLE).

#include "nes.h"
#include "nes-kit.h"
#include "kit.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void host_save_read(uint8_t *bytes, uint32_t size) { (void)bytes; (void)size; }
void host_save_write(const uint8_t *bytes, uint32_t size) { (void)bytes; (void)size; }
void host_unlock(const char *id, uint32_t size) { (void)id; (void)size; }
uint32_t host_optional_size(uint32_t slot) { (void)slot; return 0; }
uint32_t host_optional_read(uint32_t slot, uint32_t offset, uint8_t *dst, uint32_t size) { (void)slot; (void)offset; (void)dst; (void)size; return 0; }
void game_start(void) {}
void game_step(uint32_t buttons) { (void)buttons; }

static uint64_t rng_state;
static uint32_t rnd(void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 7;
  rng_state ^= rng_state << 17;
  return (uint32_t)(rng_state >> 16);
}

static uint64_t h;
static void h32(uint32_t v) { h ^= v; h *= 1099511628211ULL; }
static void hfloat(float f) { uint32_t u; memcpy(&u, &f, 4); h32(u); }
static void hpixels(const uint32_t *p, int n) { for (int i = 0; i < n; i++) h32(p[i]); }

static uint64_t frame_start;

static void apu_to_now(void) { nes_apu_run_to(frame_start + (uint64_t)nes_now()); }
static uint8_t drv_read(uint16_t a) {
  if (a == 0x4015) { apu_to_now(); return nes_apu_status(); }
  if (a >= 0x4000 && a < 0x4018 && a != 0x4016 && a != 0x4017) return 0;
  return nes_read(a);
}
static void drv_write(uint16_t a, uint8_t v) {
  if (a >= 0x4000 && a < 0x4018 && a != 0x4014 && a != 0x4016) {
    apu_to_now();
    nes_apu_write(a, v);
  } else nes_write(a, v);
}

static uint32_t frame_pixels[256 * 240];
static float snd_l[2048], snd_r[2048];

static void random_write(void) {
  uint32_t kind = rnd() % 100;
  if (kind < 48) {
    uint16_t a = (rnd() & 1) ? (uint16_t)(0x2000 + (rnd() & 7)) : (uint16_t)(0x2000 + (rnd() % 0x2000));
    drv_write(a, (uint8_t)rnd());
  } else if (kind < 78) {
    static const uint16_t regs[] = { 0x4000, 0x4001, 0x4002, 0x4003, 0x4004, 0x4005, 0x4006, 0x4007,
                                     0x4008, 0x400A, 0x400B, 0x400C, 0x400E, 0x400F, 0x4010, 0x4011, 0x4012, 0x4013, 0x4015, 0x4017 };
    uint16_t a = regs[rnd() % (sizeof regs / sizeof regs[0])];
    uint8_t v = (uint8_t)rnd();
    if (a == 0x4015) {
      if (rnd() % 4) v |= 0x10;
      if (rnd() % 3) v |= (uint8_t)(1 | 2 | 4 | 8);
    } else if (a == 0x4017) v &= (uint8_t)(0x40 | 0x80);
    drv_write(a, v);
  } else if (kind < 88) {
    if (rnd() & 1) drv_write(0x4014, (uint8_t)rnd());
    else {
      drv_write(0x2003, (uint8_t)rnd());
      for (int i = 0, n = 1 + (int)(rnd() % 8); i < n; i++) drv_write(0x2004, (uint8_t)rnd());
    }
  } else if (kind < 95) drv_write(0x4016, (uint8_t)rnd());
  else if (kind < 98) nes_mirroring(rnd() & 3);
  else {
    // one at a time: C leaves open which of a call's arguments is worked out first
    int bank = (int)(rnd() & 7);
    nes_chr_bank(bank, nes_chr + (rnd() % 4) * 0x400);
  }
}

static void random_read(void) {
  static const uint16_t ppu_regs[] = { 0x2002, 0x2004, 0x2007 };
  uint32_t kind = rnd() % 10;
  uint16_t a;
  if (kind < 5) a = ppu_regs[rnd() % 3];
  else if (kind < 7) a = (uint16_t)(0x2000 + (rnd() % 0x2000));
  else if (kind < 9) a = (rnd() & 1) ? 0x4015 : 0x4016;
  else a = 0x4017;
  h32(drv_read(a));
}

static void ppu_address(uint16_t a) {
  nes_ppu_write(0x2006, (uint8_t)(a >> 8));
  nes_ppu_write(0x2006, (uint8_t)a);
}

int main(int argc, char **argv) {
  int frames = argc > 1 ? atoi(argv[1]) : 1200;
  rng_state = argc > 2 ? strtoull(argv[2], NULL, 0) : 0x2934ULL;
  static uint8_t prg[0x8000], chr[0x2000];
  for (int i = 0; i < (int)sizeof prg; i++) prg[i] = (uint8_t)rnd();
  for (int i = 0; i < (int)sizeof chr; i++) chr[i] = (uint8_t)rnd();
  nes_prg = prg; nes_prg_size = sizeof prg;
  nes_chr = chr; nes_chr_size = sizeof chr;
  nes_chr_writable = 0;
  nes_mapper = 0;
  for (int i = 0; i < 0x800; i++) nes_ram[i] = (uint8_t)rnd();
  for (int i = 0; i < 0x2000; i++) nes_wram[i] = (uint8_t)rnd();
  nes_ppu_power();
  nes_apu_power();
  nes_ppu_wiring();
  nes_mirroring(NES_MIRROR_HORIZONTAL);
  frame_start = (uint64_t)nes_frame_dots;
  nes_apu_run_to(frame_start);
  nes_apu_drop();
  ppu_address(0x3F00);
  for (int i = 0; i < 32; i++) nes_ppu_write(0x2007, (uint8_t)(rnd() & 0x3F));
  ppu_address(0x2000);
  for (int i = 0; i < 0x800; i++) nes_ppu_write(0x2007, (uint8_t)rnd());
  double step = 48000.0 * ((double)CONSOLE_FRAME_TICKS / (double)CONSOLE_CLOCK);
  long long played = 0;
  for (int f = 0; f < frames; f++) {
    h = 14695981039346656037ULL;
    h32((uint32_t)f);
    if ((f & 15) == 0) {
      nes_mirroring((f / 16) & 3);
      nes_chr_writable = (f / 64) & 1;
    }
    nes_ppu_frame_start((uint32_t)f);
    if (rnd() % 3 == 0) {
      drv_write(0x2003, 0);
      drv_write(0x2004, (uint8_t)(20 + (rnd() % 180)));
      drv_write(0x2004, (uint8_t)rnd());
      drv_write(0x2004, (uint8_t)rnd());
      drv_write(0x2004, (uint8_t)rnd());
    }
    if (rnd() % 5 == 0) {
      int which = rnd() % 4;
      if (which == 0) { nes_spend(300 + (int)(rnd() % 30)); h32(drv_read(0x2002)); h32((uint32_t)nes_now()); }
      else if (which == 1) { nes_wait_line((int)(rnd() % 240)); h32((uint32_t)nes_now()); }
      else if (which == 2 && nes_ppu_frame_length() >= 89342) { h32((uint32_t)nes_wait_sprite0()); h32((uint32_t)nes_now()); }
      else nes_spend((int)(rnd() % 400));
    }
    int events = 4 + (int)(rnd() % 14);
    for (int e = 0; e < events; e++) {
      uint32_t r = rnd() % 10;
      if (r < 5) nes_spend((int)(rnd() % 900));
      else if (r == 5) nes_spend((int)(rnd() % 80));
      else if (r == 6) { nes_wait_line((int)(rnd() % 240)); h32((uint32_t)nes_now()); }
      else if (r == 7 && (rnd() & 7) == 0 && nes_ppu_frame_length() >= 89342) {
        h32((uint32_t)nes_wait_sprite0());
        h32((uint32_t)nes_now());
      } else nes_spend((int)(rnd() % 50));
      if (rnd() % 3 == 0) random_read();
      else random_write();
    }
    nes_ppu_frame_end();
    h32(nes_apu_status());
    nes_ppu_draw(frame_pixels);
    hpixels(frame_pixels, 256 * 240);
    uint32_t *screen = kit_screen(256, 240);
    nes_ppu_draw(screen);
    hpixels(screen, 256 * 240);
    frame_start += (uint64_t)nes_ppu_frame_length();
    nes_apu_run_to(frame_start);
    int count = (int)floor((double)(played + 1) * step) - (int)floor((double)played * step);
    played++;
    if (count > 2048) count = 2048;
    nes_apu_take(snd_l, snd_r, count);
    h32((uint32_t)count);
    for (int i = 0; i < count; i++) { hfloat(snd_l[i]); hfloat(snd_r[i]); }
    h32((uint32_t)nes_now());
    printf("%d %016llx\n", f, (unsigned long long)h);
  }
  return 0;
}
