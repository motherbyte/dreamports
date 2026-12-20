// Sonic Advance 2's own sound effects, for the optional extras that come from it (Boost Mode's start, the mid-air
// tricks): the player's Sonic Advance 2 copy's sound engine, the kit's m4a.c and apu.c, on a clock of its own, added to
// Sonic Advance's sound where that is made, as the JavaScript game's second engine is (sound/worklet.js, and the kit's
// sound/synth.js createSynth, whose frame, tick and render this is). Its tables are found as the JavaScript game finds
// them (rom/sa2.js and rom/sound.js): four music players and Sonic Advance's sound mode, which Sonic Advance 2 shares.
// It is the game's own, outside the builds that match the original's bytes.
#ifndef MATCHING

#include "sa2_sound.h"
#include "sound.h"

#define FULL_SCALE 512.0   // the 10-bit DAC swings ±512 around the bias
#define DC_POLE 0.9995     // the output's coupling capacitor, as a one-pole high-pass
#define PLAYERS 4
#define ASKED 32           // songs asked for and not yet started

static const uint8_t *rom;
static uint32_t rom_size;
static SoundLayout layout;
// (`loaded` is set by the game's thread once the tables are found, and read by the sound's)
static int loaded;
static volatile int opened_rate;

// the songs asked for, which the game's thread adds and the sound's thread takes
static int asked[ASKED];
static unsigned asked_in, asked_out;

static Apu apu;
static M4a engine;
static int8_t playing_buf[2 * 704], pending_buf[2 * 704];
static int8_t *playing = playing_buf, *pending = pending_buf;
static int cycle, next_frame, cur_l, cur_r;
static double frac = 1, in_l, in_r, out_l, out_r, ticks_per_sample = 1;

static uint32_t word(uint32_t at) { return rom[at] | rom[at + 1] << 8 | rom[at + 2] << 16 | (uint32_t)rom[at + 3] << 24; }
static int in_ewram(uint32_t v) { return v >= 0x02000000u && v < 0x02040000u; }
// a song table entry: a header in the copy, and the same music player twice (tables.js isSong)
static int is_song(uint32_t at) {
  if (at + 8 > rom_size) return 0;
  uint32_t ptr = word(at);
  int ms = rom[at + 4] | rom[at + 5] << 8;
  return ptr >= 0x08000000u && ptr < 0x08000000u + rom_size && ms < PLAYERS && (rom[at + 6] | rom[at + 7] << 8) == ms;
}

int sa2_sound_load(const uint8_t *bytes, uint32_t size, int need) {
  if (__atomic_load_n(&loaded, __ATOMIC_ACQUIRE)) return 1;
  if (!bytes || size < 0x200) return 0;
  rom = bytes;
  rom_size = size;
  // the music player table (tables.js findMusicPlayers): PLAYERS entries of {player state, track array (both EWRAM
  // pointers), track count, 0, u16}, with the song table right after it, whose first two entries are songs
  for (uint32_t at = 0; at + PLAYERS * 12 + 16 <= size; at += 4) {
    int ok = 1;
    for (int i = 0; i < PLAYERS && ok; i++) {
      uint32_t e = at + (uint32_t)i * 12;
      int tracks = rom[e + 8];
      ok = in_ewram(word(e)) && in_ewram(word(e + 4)) && tracks >= 1 && tracks <= 16 && rom[e + 9] == 0;
    }
    if (!ok || !is_song(at + PLAYERS * 12) || !is_song(at + PLAYERS * 12 + 8)) continue;
    // its layout (tables.js soundLayout): 5 DirectSound channels, master volume 15, no reverb, 10512 Hz
    __builtin_memset(&layout, 0, sizeof layout);
    layout.playerTable = at;
    layout.songTable = at + PLAYERS * 12;
    layout.players = PLAYERS;
    layout.mode.channels = 5;
    layout.mode.volume = 15;
    layout.mode.rate = 10512;
    while (layout.songTable + (uint32_t)(layout.songs + 1) * 8 <= size && is_song(layout.songTable + (uint32_t)layout.songs * 8))
      layout.songs++;
    if (layout.songs <= need) return 0;
    __atomic_store_n(&loaded, 1, __ATOMIC_RELEASE);
    return 1;
  }
  return 0;
}

int sa2_sound_ready(void) { return __atomic_load_n(&loaded, __ATOMIC_ACQUIRE) && opened_rate > 0; }

void sa2_sound_play(int song) {
  unsigned in = __atomic_load_n(&asked_in, __ATOMIC_RELAXED);
  if (in - __atomic_load_n(&asked_out, __ATOMIC_ACQUIRE) >= ASKED) return;
  asked[in % ASKED] = song;
  __atomic_store_n(&asked_in, in + 1, __ATOMIC_RELEASE);
}

// the engine anew, for the output's rate
static void open_at(int rate) {
  apu_init(&apu);
  m4a_init(&engine, rom, rom_size, &layout, &apu);
  __builtin_memset(playing_buf, 0, sizeof playing_buf);
  __builtin_memset(pending_buf, 0, sizeof pending_buf);
  cycle = next_frame = 0;
  cur_l = cur_r = 0;
  frac = 1;
  in_l = in_r = out_l = out_r = 0;
  ticks_per_sample = (double)CPU_HZ / APU_TICK / rate;
  opened_rate = rate;
}

// a GBA frame: the songs asked for since the last one start, then SoundMain, whose samples play during the next frame
static void frame(void) {
  int8_t *was = playing;
  playing = pending;
  pending = was;
  unsigned in = __atomic_load_n(&asked_in, __ATOMIC_ACQUIRE);
  for (unsigned out = asked_out; out != in; out++) {
    int song = asked[out % ASKED];
    if (song >= 0 && song < layout.songs) m4a_song_start(&engine, song);
    __atomic_store_n(&asked_out, out + 1, __ATOMIC_RELEASE);
  }
  int n = engine.samples;
  if (engine.locked) {
    __builtin_memset(playing, 0, (size_t)(2 * n));
    __builtin_memset(pending, 0, (size_t)(2 * n));
    return;
  }
  int base = m4a_frame(&engine);
  __builtin_memcpy(pending, engine.pcm + base, (size_t)n);
  __builtin_memcpy(pending + n, engine.pcm + PCM_HALF + base, (size_t)n);
}

// the hardware's mix every 256 cycles, the cycle count starting again from 0 with each frame
static void tick(void) {
  if (cycle >= next_frame) { cycle -= next_frame; next_frame = FRAME_CYCLES; apu.late = cycle; frame(); }
  int n = engine.samples, i = cycle / (FRAME_CYCLES / n);
  if (i >= n) i = n - 1;
  apu_run(&apu, APU_TICK);
  int out[2];
  apu_mix(&apu, playing[i], playing[n + i], out);
  cur_l = out[0];
  cur_r = out[1];
  cycle += APU_TICK;
}

void sa2_sound_mix(float *left, float *right, int count, int rate, double gain) {
  if (!__atomic_load_n(&loaded, __ATOMIC_ACQUIRE) || rate <= 0) return;
  if (opened_rate != rate) open_at(rate);
  double f = frac, il = in_l, ir = in_r, ol = out_l, orr = out_r;
  for (int j = 0; j < count; j++) {
    double need = ticks_per_sample, l = 0, r = 0;
    while (need > 1e-9) {
      if (f >= 1) { tick(); f -= 1; }
      double part = 1 - f < need ? 1 - f : need;
      l += cur_l * part;
      r += cur_r * part;
      f += part;
      need -= part;
    }
    l /= ticks_per_sample * FULL_SCALE;
    r /= ticks_per_sample * FULL_SCALE;
    ol = l - il + DC_POLE * ol; il = l;
    orr = r - ir + DC_POLE * orr; ir = r;
    left[j] += (float)(ol * gain);
    right[j] += (float)(orr * gain);
  }
  frac = f; in_l = il; in_r = ir; out_l = ol; out_r = orr;
}

#endif
