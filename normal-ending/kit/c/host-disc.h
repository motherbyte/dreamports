// The player's disc from a file, on a computer (host-disc.c), for a console whose games come on discs: what the page's
// reader is in the browser (kit/copy/disc.js), for an ISO, a GameCube disc (GCM), a BIN, a .cue with the files beside it,
// a CSO, a ZSO and a CHD. A program opens
// the disc before the game starts, and gives kit_host_frame the answer here, so a game that pauses for its disc's
// sectors (disc.h) is given them from the file and goes on in the same frame. A game doesn't include this, and nothing
// of it is in a game's WebAssembly.

#ifndef DREAMPORTS_HOST_DISC_H
#define DREAMPORTS_HOST_DISC_H

#include <stdint.h>
#include "disc.h"

/**
 * Opens the disc in the file at `path` and tells the game its layout, as the page does before it starts the game: its
 * kind, how many sectors it has, where a DVD's second layer starts, and its tracks, which the game then reads with
 * kit_disc_kind() and the rest (disc.h). Call it before the game starts, in place of kit_host_copy.
 *
 * It reads an ISO, of a CD or of a DVD of any size; a GameCube disc (GCM); a BIN, raw sectors of 2352 bytes; and a
 * .cue with its tracks' files, of data and of sound, with their pregaps; a CSO of version 1 or 2 and a ZSO; and a CHD
 * of version 3, 4 or 5, of a DVD or of a CD, packed with zlib, LZMA, Huffman, FLAC or their CD forms (host-unpack.h). A
 * file a .cue names is
 * opened only when its path stays in the .cue's own folder: one from the top of the computer, or with ".." in it, is
 * refused and never opened. Every hunk of a CHD is checked by its CRC.
 *
 * Returns 1; 0 when the file isn't a disc, so a program can read it as a cartridge's copy instead; or -1 when it is
 * one and can't be read, which kit_host_problem() says more of: a broken file, a CHD packed with zstd, or one that
 * holds only changes to another, its parent.
 */
int kit_host_disc(const char *path);

/** Lets go of the disc's files. */
void kit_host_disc_close(void);

/**
 * Gives the game every run of sectors it has asked for, the one it waits for first, from the file. A program calls it
 * once the game has started and after each frame, as the page does, since a game also asks ahead for what its drive
 * was told to seek to. Returns 1, or 0 when the file couldn't be read. With no disc open it does nothing.
 */
int kit_host_disc_serve(void);

/** The same, as kit_host_frame's answer to a pause (host.h): the game waits for sectors, and here they are. */
int kit_host_disc_answer(void *unused);

/**
 * Reads `count` sectors from `lba` into `to` as the console's drive reads them, 2352 bytes each on a CD and 2048 on a
 * DVD, with what the file leaves out of a CD's sectors made again: sync, header, subheader, EDC and ECC. Returns how
 * many it read, fewer past the disc's end. It's what the game is given, for a program that wants the sectors itself.
 */
uint32_t kit_host_disc_read(uint32_t lba, uint32_t count, uint8_t *to);

#endif
