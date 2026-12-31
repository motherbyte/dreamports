// The Game Boy Advance kit in C: what a game written in C sees of the console. It is the same hardware layer as the
// JavaScript kit's (kit/gba/video.js, input.js, save.js, sound/), drawn the same way to the pixel and sounding the same
// to the sample, so a game moves between the two languages with nothing else changing. It builds on what every
// console's kit in C shares (kit/c/kit.h): the copy, the save memory, the start point's words and memory, which it
// gives a game under the names below too. The page around the game, its start screen, settings, controller and
// achievements, stays the JavaScript kit's, which game.js joins to the C (kit/gba/c/README.md).
//
// A game defines two functions, which the kit calls:
//   void game_start(void)          once, with the player's copy in gba_rom
//   void game_step(uint16_t keys)  every frame, with the buttons held (KEY_A and the rest, as KEYINPUT has them,
//                                  a bit set for each button down)
// and draws each frame by writing the video hardware below. The kit draws it once the step is over.

#ifndef DREAMPORTS_GBA_H
#define DREAMPORTS_GBA_H

#include <stddef.h>
#include <stdint.h>
#include "kit.h"

#define SCREEN_W 240
#define SCREEN_H 160
#define GBA_MAX_W 512
#define GBA_MAX_H 320
#define GBA_NO_TRUE_SCROLL ((int32_t)0x80000000u)

/** How a tiled background carries on along one axis in the widescreen view's margins (kit/gba/video.js). */
typedef struct {
  int once;
  int has_box;
  int box_from, box_to;
  int edge;
} GbaWideAxis;

/** Optional metatile lookup for a background's widescreen margins when its map comes from outside 64x64 VRAM. */
typedef uint16_t (*gba_wide_tile_fn)(int bg_index, int tile_x, int tile_y, int *out_valid, void *ctx);

/** A background fixed to the view, as the original's is to its screen: where line `line` of a 240 x 160 screen in the
 *  view's middle scrolls to, for any line, above and below that screen too. `hofs` and `vofs` come holding the
 *  hardware's and are left so when the game has nothing else for them. Returns GBA_WIDE_LINE_MIRROR for a line that
 *  carries on past its map's ends turned round, where it would not repeat cleanly, or 0. With a box along x, it turns
 *  at the box's end, for a map that is drawn on only that far. */
typedef int (*gba_wide_line_fn)(int bg_index, int line, int *hofs, int *vofs, void *ctx);
#define GBA_WIDE_LINE_MIRROR 1

typedef struct {
  GbaWideAxis x, y;
  gba_wide_tile_fn tile_at;
  void *tile_ctx;
  /** When set, the whole layer is drawn by it, in the original screen too, from the view's middle, wherever the
   *  original screen is placed in the view. */
  gba_wide_line_fn line_scroll;
  void *line_ctx;
  int use_world_scroll;
  int world_scroll_x, world_scroll_y;
} GbaWideLayer;

typedef struct {
  uint16_t a, b, c;
  int true_x, true_y;
} GbaWideSprite;

typedef int (*gba_wide_win_fn)(int y, void *ctx);

/** Widescreen description passed to gba_draw_frame_wide or prepared per frame via gba_on_wide_prepare. */
typedef struct {
  int w, h;
  GbaWideLayer layers[4];
  const GbaWideSprite *sprites;
  int sprite_count;
  gba_wide_win_fn win_left[2];
  gba_wide_win_fn win_right[2];
  void *win_ctx[2];
  /** When `placed`, the original screen's left column and top line are `sx` and `sy` in the view, as where the view
   *  stops at an edge of what the game shows; otherwise it sits in the view's middle. */
  int placed, sx, sy;
} GbaWideView;
/** Where the original screen's left column and top line are in `wide` (0, 0 for NULL), as the frame is drawn. */
void gba_wide_origin(const GbaWideView *wide, int *x, int *y);

// the console's buttons, as its KEYINPUT register has them, a bit each (input.js KEY)
enum {
  KEY_A = 0x1, KEY_B = 0x2, KEY_SELECT = 0x4, KEY_START = 0x8, KEY_RIGHT = 0x10, KEY_LEFT = 0x20,
  KEY_UP = 0x40, KEY_DOWN = 0x80, KEY_R = 0x100, KEY_L = 0x200,
};

// the display registers, as byte offsets from 0x04000000 (video.js REG)
enum {
  REG_DISPCNT = 0x00, REG_BG0CNT = 0x08, REG_BG1CNT = 0x0A, REG_BG2CNT = 0x0C, REG_BG3CNT = 0x0E, REG_BG0HOFS = 0x10,
  REG_BG2PA = 0x20, REG_BG2X = 0x28, REG_BG2Y = 0x2C, REG_BG3PA = 0x30, REG_BG3X = 0x38, REG_BG3Y = 0x3C,
  REG_WIN0H = 0x40, REG_WIN1H = 0x42, REG_WIN0V = 0x44, REG_WIN1V = 0x46, REG_WININ = 0x48, REG_WINOUT = 0x4A,
  REG_MOSAIC = 0x4C, REG_BLDCNT = 0x50, REG_BLDALPHA = 0x52, REG_BLDY = 0x54,
};
#define GBA_IO_HALFWORDS (0x58 >> 1)

// The video hardware: VRAM, the colours (the backgrounds' 256, then the sprites'), OAM and the display registers,
// by halfword (gba_io[REG_BLDCNT >> 1]). Write a register with gba_write, which keeps only what the register keeps
// and restarts a rotating layer from a new reference point; the arrays can be written as they are. A build that keeps
// the console's memory at the console's addresses, as a game of twins and the function check do, defines
// GBA_CONSOLE_ADDRESSES: all four are then where the console has them, at GBA_VRAM, GBA_PALETTE, GBA_OAM and GBA_IO, so
// a pointer to one that a game keeps or makes up means what it means on the console, and the game calls
// gba_console_memory() before anything reads them. A register the console's processor can't read, as a background's
// place, gives what was written to it there, where the console gives what its bus last held (#2188).
#ifdef GBA_CONSOLE_ADDRESSES
#define gba_vram (*(uint8_t (*)[0x18000])GBA_VRAM)
#define gba_pal (*(uint16_t (*)[512])GBA_PALETTE)
#define gba_oam (*(uint16_t (*)[512])GBA_OAM)
#define gba_io (*(uint16_t (*)[GBA_IO_HALFWORDS])GBA_IO)
#else
extern uint8_t gba_vram[0x18000];
extern uint16_t gba_pal[512];
extern uint16_t gba_oam[512];
extern uint16_t gba_io[GBA_IO_HALFWORDS];
#endif

/** Writes a 16-bit display register, as the CPU or a DMA does. */
void gba_write(unsigned reg, uint16_t value);
/** Writes a 16-bit display register while keeping an unwrapped scroll coordinate for widescreen margins. */
void gba_write_true(unsigned reg, uint16_t value, int32_t true_value);
/** Reads the colours again, for an H-blank that changes them between lines. */
void gba_update_colors(void);
/** Runs `hblank(y)` after each line y is drawn, as the H-blank does, or nothing with NULL. */
void gba_on_hblank(void (*hblank)(int y));
/** A picture put behind everything the scene draws, 240 × 160 words of colour as the frame has them, or NULL. */
extern const uint32_t *gba_underlay;
/** A BGR555 colour as 8 bits a channel, red in the lowest byte. */
uint32_t gba_color555(uint16_t c);
/**
 * Draws a frame into `out`, 240 × 160 words (or the active widescreen view when set via gba_set_wide), red in the
 * lowest byte and 0xFF above blue, as an ImageData holds them. The registers are as they were before it afterwards,
 * so a frame can be drawn again.
 */
void gba_draw_frame(uint32_t *out);
/** Draws a frame into `out` with an explicit widescreen view (`w` × `h`), or 240 × 160 when `wide` is NULL. */
void gba_draw_frame_wide(uint32_t *out, const GbaWideView *wide);
/** What each pixel of the frame last drawn is of, when asked for with gba_keep_depth(1), for a game that draws
 *  something of its own over the frame and has to put it behind what the console would: the priority of the
 *  background or sprite on top (0 in front to 3), times 2, plus 1 for a background or the backdrop. A line's pixels
 *  are where the frame has them, the view's width apart. */
extern uint8_t gba_depth[GBA_MAX_W * GBA_MAX_H];
void gba_keep_depth(int on);
/** Sets the active widescreen view for gba_draw_frame and gba_draw_lines_to, or NULL for 240 × 160. */
void gba_set_wide(const GbaWideView *wide);
/** Registers a callback invoked before a frame's lines start drawing to populate `GbaWideView` (NULL to clear). */
void gba_on_wide_prepare(void (*fn)(GbaWideView *view));
/** Registers a callback invoked when the launcher/page calls `dp_view_set(width, height)`. */
void gba_on_view_set(int (*fn)(int width, int height));
/** Registers a callback invoked after the frame's hardware composition completes on `out`. */
void gba_on_post_draw(void (*fn)(uint32_t *out, int w, int h, int ox, int oy));
/** Current requested view dimensions (updated by `dp_view_set`). */
int gba_view_width(void);
int gba_view_height(void);
/**
 * Draws the frame's lines up to line `y` not drawn yet into `out`, with what the video hardware holds now, each with
 * its H-blank after it (gba_on_hblank), for a game that keeps the console's time: the console draws each line as its
 * H-blank starts, so a change the game makes while the picture is drawn shows only on the lines after it. The frame's
 * own draw then draws the rest. A `y` lower than the lines drawn starts a new frame's.
 */
void gba_draw_lines_to(int y, uint32_t *out);
/** The same into the frame the page shows (dp_draw), as the console's clock reaches line `y`'s H-blank
 *  (gba_clock_on_line). */
void gba_draw_line_now(int y);

// The player's copy of the game, which game.js checked against the versions the game supports, its save memory, the
// words of the page's address and memory for the game, as every console's kit in C has them (kit/c/kit.h), under the
// Game Boy Advance's names: gba_save(size) and gba_save_write() for the cartridge's save memory, gba_start_point(name)
// and gba_start_number(name, absent) for a recording's start point, and gba_alloc(size).
#define gba_rom kit_copy
#define gba_rom_size kit_copy_size
#define gba_save kit_save
#define gba_save_write kit_save_write
#define gba_start_point kit_start_point
#define gba_start_number kit_start_number
#define gba_alloc kit_alloc

/** The BIOS's LZ77UnCompWram: unpacks the LZ77 data at `src`, of which `srcSize` bytes can be read, into `dst`, at
 *  most `max` bytes, and returns how many it wrote. */
uint32_t gba_lz77(const uint8_t *src, uint32_t srcSize, uint8_t *dst, uint32_t max);
/** The BIOS's LZ77UnCompVram into gba_vram from byte `at`: VRAM takes halfwords, so each even byte waits for the odd one
 *  after it, and a copy that reads the waiting byte gets what VRAM held there before
 *  (kit/gba/notes/lz77-to-vram-writes-a-halfword-at-a-time.md). Returns how many bytes it wrote. */
uint32_t gba_lz77_vram(const uint8_t *src, uint32_t srcSize, uint32_t at);
/** The BIOS's Sqrt: the whole part of the square root of `n`. */
int gba_sqrt(uint32_t n);
/** The BIOS's ArcTan2, as the console works it out: the angle from (0, 0) to (`x`, `y`), 0 to 0xFFFF a full turn. */
int gba_arctan2(int x, int y);

// The console's memory at the console's own addresses (memory.c), for a game whose every function is a twin of one of
// the original's (docs/STANDARD.md): its work memory, its colours, video memory and sprites' list, and its cartridge.
#define GBA_EWRAM 0x02000000u
#define GBA_EWRAM_BYTES 0x40000u
#define GBA_IWRAM 0x03000000u
#define GBA_IWRAM_BYTES 0x8000u
#define GBA_IO 0x04000000u
// the registers, and a few more the console shows again further on, which a game keeps past them
#define GBA_IO_BYTES 0x420u
#define GBA_PALETTE 0x05000000u
#define GBA_VRAM 0x06000000u
#define GBA_OAM 0x07000000u
#define GBA_CARTRIDGE 0x08000000u
/** Makes the console's work memory real at its addresses, zeroed: 256 KB from 0x02000000 and 32 KB from 0x03000000,
 *  and, built with GBA_CONSOLE_ADDRESSES, the registers, the colours, video memory and sprites' list from 0x04000000,
 *  0x05000000, 0x06000000 and 0x07000000. With `cartridge`, the player's copy is at 0x08000000 too, and gba_rom is that address from then on.
 *  Call it first thing in game_start, before anything asks for memory. Only as WebAssembly. */
void gba_console_memory(int cartridge);
/** Writes one byte to video memory at byte `at`, as the console does: video memory takes 16 bits at a time, so the byte
 *  lands in both halves of its halfword, and one written among the sprites' tiles is lost. */
void gba_vram_write8(uint32_t at, uint8_t value);
// a load of the original's where the console has no memory (bus.h)
#include "bus.h"

/** The buttons held at the V-blank that ends this frame, as KEYINPUT has them, for a game that reads them there as
 *  well as at the frame's start, as a soft reset's V-blank does: what the page finds held as the frame ends, or what a
 *  proof tool says the next frame holds, as the original's frames are counted from the V-blank before them
 *  (input.js nextHeld). Without either, the frame's own buttons. */
uint16_t gba_vblank_keys(void);

// The sound: Nintendo's sound engine (MusicPlayer2000, or "m4a") and the sound hardware, playing the songs and
// sounds in the player's copy, as the JavaScript kit's sound/ does to the sample. gba_sound_start finds the engine's
// tables and starts it with the game's sound mode, from its DEFAULT_SOUND_MODE: `players` music players, `channels`
// DirectSound channels, master `volume` 1 to 15, `rate` samples a second (10512 for SOUND_MODE_FREQ_10512) and
// `reverb` 0 to 127. It returns 0 when the copy has no such tables, and the game stays silent. Each call after it
// plays at the start of the next sound frame, as the original's calls during a frame are sequenced on the next, and
// each is named for the sound library's function it stands for.
int gba_sound_start(int players, int channels, int volume, int rate, int reverb);
/** The versions of the sound library the kit knows, for gba_sound_start_library. Sonic Battle's is the one the engine's
 *  cycle counts were first measured on, and the one gba_sound_start takes; Sonic Advance's has every place in SoundMain
 *  measured on its own code, cycle for cycle (#1240). */
enum { LIBRARY_SONIC_BATTLE, LIBRARY_SONIC_ADVANCE, LIBRARIES };
/** gba_sound_start for a game with another version of the library: what SoundMain's work costs, and how it starts. */
int gba_sound_start_library(int library, int players, int channels, int volume, int rate, int reverb);
/** The same with the music players' table at `playerTable` in the copy, as the JavaScript kit's soundLayout takes it:
 *  `voicesEndOnChip` for a game whose voices end on the chip, and `soundMainAt` where SoundMain's wave write lands. */
int gba_sound_start_layout(uint32_t playerTable, int players, int channels, int volume, int rate, int reverb,
                           int voicesEndOnChip, int soundMainAt);
/** For a game that soft resets into a program it unpacked into the console's work RAM, with a sound engine of its own, as
 *  Sonic Advance does into Tiny Chao Garden: the program, LZ77 at `romOffset` in the copy and `size` bytes unpacked at
 *  0x02000000, is unpacked where the sound runs too, and the engine starts again from nothing with the program's tables,
 *  its music players' table at `playerTable`, an address in the program, and its sound mode, as the program's
 *  m4aSoundInit leaves it. The sound chip goes on as it was. Songs played after it are the program's. */
int gba_sound_start_program(uint32_t romOffset, uint32_t size, uint32_t playerTable, int library, int players, int channels,
                            int volume, int rate, int reverb);
/** gba_sound_start_library for the copy's own game once such a program soft resets back into it, as Tiny Chao Garden's
 *  Save & Exit does into Sonic Advance: the engine starts again from nothing with the copy's tables, and the sound chip
 *  goes on as it was. */
int gba_sound_start_after_program(int library, int players, int channels, int volume, int rate, int reverb);
/** For a game whose SoundMain runs well into the console's frame: from the next sound frame, SoundMain's writes to the
 *  sound chip's four channels land `cycles` into its frame plus what SoundMain has counted so far, while the game's own
 *  calls write at once, as a square's phase lasts from note to note
 *  (kit/gba/notes/a-squares-notes-land-where-soundmain-runs.md). Where SoundMain runs depends on what the game's V-blank
 *  does before it, so a game can give it for one screen and 0, the default, which writes at once, for the rest; a reset
 *  of the engine goes back to the place it had when it started. */
void gba_sound_psg_at(int cycles);
/** For a game whose square notes have to keep the original's phase from power-on, with gba_sound_psg_at: the sound
 *  chip's squares and frame sequencer count their time as mGBA does from the console's power-on, `powerOnBefore` cycles
 *  before the chip's clock started (kit/gba/notes/a-squares-phase-runs-from-power-on.md). */
void gba_sound_chip_clock(int powerOnBefore);
/** With gba_sound_psg_at, the DMA that halts the CPU while SoundMain runs, in the chip's frame: the sound FIFO's first
 *  refill each frame, one every 16 samples after it, each taking `fifoCost` cycles, and the first visible line's
 *  H-blank, where the H-blank DMA gba_sound_hblank_dma names lands, one a line after it. Like gba_sound_psg_at, given
 *  before gba_sound_start it holds from the start and through a reset of the engine. */
void gba_sound_dma_at(int fifoAt, int fifoCost, int hblankAt);
/** The H-blank DMA a frame's V-blank starts, while the game has one on, for the next sound frame's SoundMain, which
 *  runs as its first lines are drawn: the cycles it takes from the CPU at each visible line. */
void gba_sound_hblank_dma(int cycles);
/** The next sound frame's SoundMain starts `cycles` later than it does in others, where the game's own work runs past
 *  its place, as it does where the original loads a screen. */
void gba_sound_late(int cycles);
/** The game's SoundMain doesn't run in the next `frames` sound frames, as when its loop is held up past their V-blanks
 *  by a long piece of work: the engine stands still, the sound chip goes on with its last notes, and the DMA goes on
 *  round the DirectSound samples, so those of some frames before play again. */
void gba_sound_missed(int frames);
/** After gba_sound_start, for a game whose picture depends on how long the console's sound work takes, as the
 *  JavaScript kit's countCycles: a silent engine of its own runs a frame as each of the game's frames ends, so what
 *  gba_sound_frame_cycles says is the same in a player's browser as under the proof tools. */
int gba_sound_count_cycles(void);
/** With gba_sound_count_cycles, how many of the console's cycles the last frame's SoundMain took, as the JavaScript
 *  kit's frameCycles(), or -1 without it. */
int gba_sound_frame_cycles(void);
/** With gba_sound_count_cycles, music player `player`'s status (MusicPlayerInfo's status) in that silent engine, as a
 *  game that reads its players finds it in a frame, such as a sound test that watches whether a song still plays; 0
 *  without it. */
uint32_t gba_sound_player_status(int player);
/** With gba_sound_count_cycles, `frames` frames of SoundMain with nothing playing, for a start point that leaves out
 *  what led to it, as the JavaScript kit's framesGoneBy(). */
void gba_sound_frames_gone_by(int frames);
/** For a start point that leaves out what led to it, the frames the sound has already played: the engine, with the
 *  calls before this one, runs `frames` frames at once, unheard, so the music is where the original's is. */
void gba_sound_played_for(int frames);
/** For a game that runs the console's own sound engine itself, in the console's memory: the kit is only the sound
 *  hardware from here. The game then gives it each sound register as it writes it (0x60 to 0x9F from 0x04000000, a
 *  byte), and once a frame the samples the console's DMA feeds FIFO A and FIFO B during it, `count` of each. */
void gba_sound_console(void);
void gba_sound_console_write(int reg, int value);
void gba_sound_console_samples(const int8_t *a, const int8_t *b, int count);
/** With the kit's clock (clock.h): the two FIFOs' samples from the clock, as the console plays them, each at its
 *  timer's overflow, in place of gba_sound_console_samples, with the first frame of sound starting at `from`, in
 *  cycles from power-on. */
void gba_sound_console_fifo(uint64_t from);
/** m4aSoundInit after a soft reset: the engine starts again from nothing, with the sound chip as it was. */
void gba_sound_reset(void);
/** m4aSongNumStart */
void gba_sound_play(int song);
/** The number of the music player song `song` plays on, from the copy's song table, or -1. */
int gba_sound_song_player(int song);
/** How many frames song `song` plays on music player `player` before it ends, counted as a task that watches the
 *  player's status from the frame after it starts sees it, such as one that waits for a jingle to end (the JavaScript
 *  kit's songFrames): an engine of its own plays it, unheard. Up to a minute's worth. */
int gba_sound_song_frames(int player, int song);
/** m4aSongNumStartOrChange: starts the song unless it is already playing on its player */
void gba_sound_play_or_change(int song);
/** m4aSongNumStartOrContinue: restarts a different song or an ended one, and lets a stopped one go on */
void gba_sound_start_or_continue(int song);
/** m4aSongNumStop */
void gba_sound_stop(int song);
/** m4aSongNumStart, then m4aMPlayImmInit and m4aMPlayPitchControl on its player (pitch in 1/256 semitones) */
void gba_sound_play_pitched(int song, int pitch);
/** MPlayStart with the song on music player `player` */
void gba_sound_start_on(int player, int song);
/** MPlayStop on music player `player` */
void gba_sound_stop_player(int player);
/** m4aMPlayContinue on music player `player` */
void gba_sound_continue_player(int player);
/** m4aMPlayImmInit on music player `player` */
void gba_sound_imm_init(int player);
/** m4aMPlayPitchControl, m4aMPlayVolumeControl (256 is full) and m4aMPlayPanpotControl (-64 left, +63 right) on the
 *  tracks `bits` of music player `player` */
void gba_sound_pitch(int player, int bits, int pitch);
void gba_sound_volume(int player, int bits, int volume);
void gba_sound_pan(int player, int bits, int pan);
/** m4aMPlayFadeIn and m4aMPlayFadeOut on music player `player`, a step every `speed` frames */
void gba_sound_fade_in(int player, int speed);
void gba_sound_fade_out(int player, int speed);
/** Where in the frame the next song's wave write lands, in cycles, as mGBA measures it, and as the JavaScript kit's
 *  sound call 'waveAt' does (m4a.js): a song's first wave note begins at another place in its wave without it. */
void gba_sound_wave_at(int at);
/** m4aMPlayTempoControl on the music (0x100 is normal speed) */
void gba_sound_tempo(int tempo);
/** m4aMPlayAllStop and m4aMPlayAllContinue: every music player stops, or goes on from where it stopped */
void gba_sound_stop_all(void);
void gba_sound_continue_all(void);
/** A call for the game's own music manager (game_sound_frame in sound.h), queued with the engine's: `op` from
 *  SOUND_OP_MANAGER on. */
enum { SOUND_OP_MANAGER = 64 };
void gba_sound_manager_call(int op, int a, int b, int c);
/** m4aSoundVSyncOff and m4aSoundVSyncOn: the mixing cleared and held, as a game does around a flash write */
void gba_sound_vsync_off(void);
void gba_sound_vsync_on(void);

// The link cable, for a game that drives the serial port itself in its multi-player mode (link.c, link.js).
/** The game's own copy of the registers, by how far each is from 0x04000000, 0x400 bytes, and what runs its interrupt
 *  function for the interrupts in `flags`, as IF has them, between two frames. */
void gba_link_port(uint16_t *registers, void (*interrupt)(uint16_t flags));
/** SIOCNT as the processor reads it, when the game's copy of it holds `kept`: in the multi-player mode, the
 *  bits the port itself sets are the cable's, or an empty port's. */
uint16_t gba_link_control(uint16_t kept);
/** Whether this console is on a cable, which then runs timer 3's interrupt as well as the port's: a game that tells the
 *  clock what it writes (clock.h) leaves timer 3 out while it is. */
int gba_linked(void);

// what a game defines
void game_start(void);
void game_step(uint16_t keys);

#endif
