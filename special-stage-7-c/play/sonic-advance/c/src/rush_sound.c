// Sonic Rush's own sound effects (Nintendo DS), for the optional boost: a sequence from the player's Sonic Rush
// ROM played the way the DS plays it, in three parts on the DS's clocks. This is src/sound/nitro.js in C,
// function by function, making the same samples.
// - NitroSystem's sequence player on the ARM9 (snd_player.c and sndarc_player.c in RushRE's Sonic Rush
//   Adventure decompilation): which player a sequence takes, how many it may hold, its volume.
// - NitroSDK's sequencer and channels on the ARM7, once a sound frame: tracks reading the sequence, notes on
//   channels with their envelope, sweep and LFO, worked into the timer, volume and pan the hardware takes.
// - The DS sound hardware those settings drive (melonDS's SPU.cpp): sixteen channels of PCM, ADPCM, square
//   waves or noise, mixed every 1024 cycles.
// The sound archive and the SDK's tables come from the ROM; the BIOS's pitch and volume tables are worked out
// from their formulas and written here. The archive is read where it lies in memory, every read checked
// against its size: a read outside it gives zero, so a damaged archive plays wrong or stays silent.
// It is the game's own, outside the builds that match the original's bytes.
#ifndef MATCHING

#include "rush_sound.h"

// the mixing below must round each step on its own, as the JavaScript does
#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#define DS_HZ 33513982.0            // the ARM7's bus clock
#define FRAME_CYCLES (0xAA8 * 64)   // the sound thread's alarm: a sound frame every 174592 cycles (5.21 ms)
#define MIX_CYCLES 1024             // the mixer: an output sample every 1024 cycles
#define FULL_SCALE 32768.0          // the mixer's 16-bit output, the same 10-bit DAC swing as the GBA's ±512
#define PSG_TIMER 8006              // a square wave's or the noise's timer at its instrument's base key

// the BIOS's tables (its GetPitchTable and GetVolumeTable calls):
// PITCH[i] = round(65536 * (2 ^ (i / 768) - 1))
static const uint16_t PITCH[768] = {
    0, 59, 118, 178, 237, 296, 356, 415, 475, 535, 594, 654, 714, 773, 833, 893,
    953, 1013, 1073, 1134, 1194, 1254, 1314, 1375, 1435, 1496, 1556, 1617, 1677, 1738, 1799, 1859,
    1920, 1981, 2042, 2103, 2164, 2225, 2287, 2348, 2409, 2471, 2532, 2593, 2655, 2716, 2778, 2840,
    2902, 2963, 3025, 3087, 3149, 3211, 3273, 3335, 3397, 3460, 3522, 3584, 3647, 3709, 3772, 3834,
    3897, 3960, 4022, 4085, 4148, 4211, 4274, 4337, 4400, 4463, 4526, 4590, 4653, 4716, 4780, 4843,
    4907, 4971, 5034, 5098, 5162, 5226, 5289, 5353, 5417, 5481, 5546, 5610, 5674, 5738, 5803, 5867,
    5932, 5996, 6061, 6125, 6190, 6255, 6320, 6384, 6449, 6514, 6579, 6645, 6710, 6775, 6840, 6906,
    6971, 7037, 7102, 7168, 7233, 7299, 7365, 7431, 7496, 7562, 7628, 7694, 7761, 7827, 7893, 7959,
    8026, 8092, 8159, 8225, 8292, 8358, 8425, 8492, 8559, 8626, 8693, 8760, 8827, 8894, 8961, 9028,
    9096, 9163, 9230, 9298, 9366, 9433, 9501, 9569, 9636, 9704, 9772, 9840, 9908, 9976, 10045, 10113,
    10181, 10250, 10318, 10386, 10455, 10524, 10592, 10661, 10730, 10799, 10868, 10937, 11006, 11075, 11144, 11213,
    11283, 11352, 11421, 11491, 11560, 11630, 11700, 11769, 11839, 11909, 11979, 12049, 12119, 12189, 12259, 12330,
    12400, 12470, 12541, 12611, 12682, 12752, 12823, 12894, 12965, 13036, 13106, 13177, 13249, 13320, 13391, 13462,
    13533, 13605, 13676, 13748, 13819, 13891, 13963, 14035, 14106, 14178, 14250, 14322, 14394, 14467, 14539, 14611,
    14684, 14756, 14829, 14901, 14974, 15046, 15119, 15192, 15265, 15338, 15411, 15484, 15557, 15630, 15704, 15777,
    15850, 15924, 15997, 16071, 16145, 16218, 16292, 16366, 16440, 16514, 16588, 16662, 16737, 16811, 16885, 16960,
    17034, 17109, 17183, 17258, 17333, 17408, 17483, 17557, 17633, 17708, 17783, 17858, 17933, 18009, 18084, 18160,
    18235, 18311, 18387, 18462, 18538, 18614, 18690, 18766, 18842, 18918, 18995, 19071, 19147, 19224, 19300, 19377,
    19454, 19530, 19607, 19684, 19761, 19838, 19915, 19992, 20070, 20147, 20224, 20302, 20379, 20457, 20534, 20612,
    20690, 20768, 20846, 20924, 21002, 21080, 21158, 21236, 21315, 21393, 21472, 21550, 21629, 21708, 21786, 21865,
    21944, 22023, 22102, 22181, 22260, 22340, 22419, 22498, 22578, 22658, 22737, 22817, 22897, 22977, 23056, 23136,
    23216, 23297, 23377, 23457, 23537, 23618, 23698, 23779, 23860, 23940, 24021, 24102, 24183, 24264, 24345, 24426,
    24507, 24589, 24670, 24752, 24833, 24915, 24996, 25078, 25160, 25242, 25324, 25406, 25488, 25570, 25652, 25735,
    25817, 25900, 25982, 26065, 26148, 26230, 26313, 26396, 26479, 26562, 26645, 26729, 26812, 26895, 26979, 27062,
    27146, 27230, 27313, 27397, 27481, 27565, 27649, 27733, 27818, 27902, 27986, 28071, 28155, 28240, 28324, 28409,
    28494, 28579, 28664, 28749, 28834, 28919, 29005, 29090, 29175, 29261, 29346, 29432, 29518, 29604, 29690, 29776,
    29862, 29948, 30034, 30120, 30207, 30293, 30380, 30466, 30553, 30640, 30727, 30814, 30900, 30988, 31075, 31162,
    31249, 31337, 31424, 31512, 31599, 31687, 31775, 31863, 31951, 32039, 32127, 32215, 32303, 32392, 32480, 32568,
    32657, 32746, 32834, 32923, 33012, 33101, 33190, 33279, 33369, 33458, 33547, 33637, 33726, 33816, 33906, 33995,
    34085, 34175, 34265, 34355, 34446, 34536, 34626, 34717, 34807, 34898, 34988, 35079, 35170, 35261, 35352, 35443,
    35534, 35626, 35717, 35808, 35900, 35991, 36083, 36175, 36267, 36359, 36451, 36543, 36635, 36727, 36820, 36912,
    37004, 37097, 37190, 37282, 37375, 37468, 37561, 37654, 37747, 37841, 37934, 38028, 38121, 38215, 38308, 38402,
    38496, 38590, 38684, 38778, 38872, 38966, 39061, 39155, 39250, 39344, 39439, 39534, 39629, 39724, 39819, 39914,
    40009, 40104, 40200, 40295, 40391, 40486, 40582, 40678, 40774, 40870, 40966, 41062, 41158, 41255, 41351, 41448,
    41544, 41641, 41738, 41835, 41932, 42029, 42126, 42223, 42320, 42418, 42515, 42613, 42710, 42808, 42906, 43004,
    43102, 43200, 43298, 43396, 43495, 43593, 43692, 43790, 43889, 43988, 44087, 44186, 44285, 44384, 44483, 44583,
    44682, 44781, 44881, 44981, 45081, 45180, 45280, 45381, 45481, 45581, 45681, 45782, 45882, 45983, 46083, 46184,
    46285, 46386, 46487, 46588, 46690, 46791, 46892, 46994, 47095, 47197, 47299, 47401, 47503, 47605, 47707, 47809,
    47912, 48014, 48117, 48219, 48322, 48425, 48528, 48631, 48734, 48837, 48940, 49044, 49147, 49251, 49354, 49458,
    49562, 49666, 49770, 49874, 49978, 50082, 50187, 50291, 50396, 50500, 50605, 50710, 50815, 50920, 51025, 51131,
    51236, 51341, 51447, 51552, 51658, 51764, 51870, 51976, 52082, 52188, 52295, 52401, 52507, 52614, 52721, 52827,
    52934, 53041, 53148, 53256, 53363, 53470, 53578, 53685, 53793, 53901, 54008, 54116, 54224, 54333, 54441, 54549,
    54658, 54766, 54875, 54983, 55092, 55201, 55310, 55419, 55529, 55638, 55747, 55857, 55966, 56076, 56186, 56296,
    56406, 56516, 56626, 56736, 56847, 56957, 57068, 57179, 57289, 57400, 57511, 57622, 57734, 57845, 57956, 58068,
    58179, 58291, 58403, 58515, 58627, 58739, 58851, 58964, 59076, 59189, 59301, 59414, 59527, 59640, 59753, 59866,
    59979, 60092, 60206, 60319, 60433, 60547, 60661, 60774, 60889, 61003, 61117, 61231, 61346, 61460, 61575, 61690,
    61805, 61920, 62035, 62150, 62265, 62381, 62496, 62612, 62727, 62843, 62959, 63075, 63191, 63308, 63424, 63540,
    63657, 63774, 63890, 64007, 64124, 64241, 64358, 64476, 64593, 64711, 64828, 64946, 65064, 65182, 65300, 65418,
};
// VOLUME[i] = min(127, round(128 * 10 ^ (dB / 200) * scale)) for dB = i - 723, with scale 16 under -240 dB,
// 4 under -120, 2 under -60 and 1 above, and 126 at 602, 662 and 722
static const uint8_t VOLUME[724] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 10, 10, 10,
    10, 11, 11, 11, 11, 11, 11, 11, 11, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 14,
    14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 16, 16, 16, 16, 16, 16, 17, 17, 17, 17, 17, 18, 18,
    18, 18, 18, 19, 19, 19, 19, 20, 20, 20, 20, 20, 21, 21, 21, 21, 22, 22, 22, 22, 23, 23, 23, 24,
    24, 24, 24, 25, 25, 25, 25, 26, 26, 26, 27, 27, 27, 28, 28, 28, 29, 29, 29, 30, 30, 30, 31, 31,
    31, 32, 32, 32, 33, 33, 34, 34, 34, 35, 35, 36, 36, 36, 37, 37, 38, 38, 39, 39, 39, 40, 40, 41,
    41, 42, 42, 43, 43, 44, 44, 45, 45, 46, 46, 47, 47, 48, 49, 49, 50, 50, 51, 51, 52, 53, 53, 54,
    54, 55, 56, 56, 57, 58, 58, 59, 60, 60, 61, 62, 63, 63, 64, 65, 66, 66, 67, 68, 69, 69, 70, 71,
    72, 73, 74, 74, 75, 76, 77, 78, 79, 80, 81, 82, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 93, 94,
    95, 96, 97, 98, 99, 100, 101, 103, 104, 105, 106, 107, 109, 110, 111, 113, 114, 115, 117, 118, 119, 121, 122, 123,
    125, 126, 127, 32, 33, 33, 33, 34, 34, 35, 35, 35, 36, 36, 37, 37, 38, 38, 38, 39, 39, 40, 40, 41,
    41, 42, 42, 43, 43, 44, 44, 45, 45, 46, 46, 47, 47, 48, 48, 49, 49, 50, 51, 51, 52, 52, 53, 54,
    54, 55, 55, 56, 57, 57, 58, 59, 59, 60, 61, 62, 62, 63, 64, 64, 65, 66, 67, 67, 68, 69, 70, 71,
    71, 72, 73, 74, 75, 76, 77, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93,
    94, 95, 96, 98, 99, 100, 101, 102, 103, 105, 106, 107, 108, 109, 111, 112, 113, 115, 116, 117, 119, 120, 121, 123,
    124, 126, 126, 64, 65, 66, 67, 67, 68, 69, 70, 71, 71, 72, 73, 74, 75, 76, 76, 77, 78, 79, 80, 81,
    82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 100, 101, 102, 103, 104, 105, 107,
    108, 109, 110, 112, 113, 114, 116, 117, 118, 120, 121, 123, 124, 125, 126, 64, 65, 66, 66, 67, 68, 69, 70, 70,
    71, 72, 73, 74, 75, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93,
    94, 95, 96, 97, 98, 99, 101, 102, 103, 104, 105, 106, 108, 109, 110, 111, 113, 114, 115, 117, 118, 119, 121, 122,
    124, 125, 126, 127,
};

enum { PCM, PSG, NOISE };                                   // channel types
enum { ATTACK, DECAY, SUSTAIN, RELEASE };                   // envelope stages
enum { LFO_PITCH, LFO_VOLUME, LFO_PAN };
enum { SYNC_START = 1, SYNC_STOP = 2, SYNC_TIMER = 4, SYNC_VOLUME = 8, SYNC_PAN = 16 };
enum { DROP, FINISH };                                      // why a channel leaves its track
enum { INST_PCM = 1, INST_PSG = 2, INST_NOISE = 3, INST_DRUMSET = 16, INST_KEYSPLIT = 17 };
enum { ARG_U8, ARG_S16, ARG_VARLEN, ARG_RANDOM, ARG_VARIABLE, ARG_NONE };
enum { PLAYERS = 16, TRACKS = 32, CHANNELS = 16, PLAYER_TRACKS = 16, COMMANDS = 64 };
enum { STEP_LIMIT = 0x10000 };                              // commands a track may read in one tick

static const uint8_t ALLOC_ORDER[CHANNELS] = { 4, 5, 6, 7, 2, 0, 3, 1, 8, 9, 10, 11, 14, 12, 15, 13 };
static const uint8_t VOLUME_SHIFT[4] = { 0, 1, 2, 4 };      // for comparing two channels' volumes
static const uint8_t DIV_SHIFT[4] = { 4, 3, 2, 0 };         // SOUNDxCNT's divider as the mixer's shift

static const uint16_t ADPCM_STEP[89] = {
    0x0007, 0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x0010, 0x0011, 0x0013, 0x0015, 0x0017, 0x0019, 0x001C, 0x001F,
    0x0022, 0x0025, 0x0029, 0x002D, 0x0032, 0x0037, 0x003C, 0x0042, 0x0049, 0x0050, 0x0058, 0x0061, 0x006B, 0x0076, 0x0082, 0x008F,
    0x009D, 0x00AD, 0x00BE, 0x00D1, 0x00E6, 0x00FD, 0x0117, 0x0133, 0x0151, 0x0173, 0x0198, 0x01C1, 0x01EE, 0x0220, 0x0256, 0x0292,
    0x02D4, 0x031C, 0x036C, 0x03C3, 0x0424, 0x048E, 0x0502, 0x0583, 0x0610, 0x06AB, 0x0756, 0x0812, 0x08E0, 0x09C3, 0x0ABD, 0x0BD0,
    0x0CFF, 0x0E4C, 0x0FBA, 0x114C, 0x1307, 0x14EE, 0x1706, 0x1954, 0x1BDC, 0x1EA5, 0x21B6, 0x2515, 0x28CA, 0x2CDF, 0x315B, 0x364B,
    0x3BB9, 0x41B2, 0x4844, 0x4F7E, 0x5771, 0x602F, 0x69CE, 0x7462, 0x7FFF,
};
static const int8_t ADPCM_INDEX[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

/** A file of the archive: where it starts in it and how long it is, both inside the archive. */
typedef struct { uint32_t start, size; } File;
/** A wave of a wave archive (SNDWaveParam) and where its samples lie in the archive. */
typedef struct { int32_t format, loop, timer, loopStart; uint32_t loopLen, data, dataLen; } Wave;
/** A bank: its file and its four wave archives. */
typedef struct { int32_t valid; File f; uint16_t arcs[4]; } Bank;
/** An instrument of a bank. */
typedef struct { int32_t type, wave0, wave1, key, attack, decay, sustain, release, pan; } Inst;
/** A sequence archive's sound: its data and where it starts, its bank, volume, priorities, player. */
typedef struct { File data; uint32_t base; int64_t start; int32_t bank, volume, channelPrio, playerPrio, playerNo; } SeqSound;
typedef struct { int32_t target, speed, depth, range, delay, delayCounter, counter; } Lfo;

/** One of the sixteen hardware channels (melonDS SPUChannel), set up and started by the channels above. */
typedef struct {
    int32_t on, keyOn, format, repeat, volume, shift, pan, duty, reload;
    uint32_t data, dataLen;
    int32_t loopPos, length, timer, pos, sample, noise, adpcm, index, adpcmLoop, indexLoop, byte;
} Hardware;

/** A channel as the SDK drives it (SNDExChannel). `track` is the track it plays for, or -1. */
typedef struct {
    int32_t type, active, start, autoSweep, sync, key, rootKey, velocity;
    int32_t initPan, userDecay, userDecay2, userPitch, userPan, panRange;
    int64_t envelope;
    int32_t envStatus, attack, decay, sustain, release;
    int32_t prio, volume, timer, pan, waveTimer, duty;
    Wave wave;
    Lfo lfo;
    int32_t sweepPitch, sweepCounter, sweepLength, length, track;
} Channel;

/** A track of a sequence. `cur` is where it reads in its data, or -1 while it waits to be opened. */
typedef struct {
    File data;
    uint32_t base;
    int64_t cur, stack[3];
    int32_t loops[3], depth;
    int32_t noteWait, muted, tie, noteFinishWait, portamento, cmp, channelMask;
    int32_t program, prio, volume, volume2, extFader, pan, extPan, pitchBend, extPitch;
    int32_t attack, decay, sustain, release, panRange, bendRange, portaKey, portaTime, sweepPitch, transpose;
    Lfo mod;
    int32_t wait, channelCount;
    uint8_t channels[CHANNELS];   // its notes' channels, the newest first
    uint8_t used;
} Track;

/** One of the ARM7's sequence players. Its tracks are numbers into the pool, or -1. */
typedef struct {
    int32_t active, prepared, paused, tempo, tempoRatio, volume, extFader, prio;
    int64_t tempoCounter;
    Bank bank;
    int8_t tracks[PLAYER_TRACKS];
    int16_t vars[16];
} Player;

/** NitroSystem's hold on a player: the ARM7's player, the archive's player number, the priority. */
typedef struct { int32_t player, playerNo, prio; } SeqPlayer;

static struct {
    const uint8_t *sdat;
    uint32_t size, info, fat;
    int32_t opened;
    int16_t dBsq[128], decibel[128];
    uint8_t sine[33], attackTable[19];
    Hardware hw[CHANNELS];
    Channel channels[CHANNELS];
    Player players[PLAYERS];
    Track tracks[TRACKS];
    SeqPlayer seqPlayers[PLAYERS];   // lowest priority first
    int32_t seqPlayerCount;
    int16_t globals[16];
    int32_t commands[COMMANDS][2], commandCount;
    int32_t tracksFree;
    uint32_t random;
    int64_t nextFrame, nextMix;
    int32_t curL, curR;
    double frac, mixesPerSample;
} S;

// ---- the JavaScript's numbers ----

/** A whole number as a 32-bit one, the way `| 0` and the shifts take it. */
static int32_t wrap32(int64_t v) { return (int32_t)(uint32_t)(uint64_t)v; }
/** `v << n` on 32 bits. */
static int32_t shl32(int32_t v, int n) { return (int32_t)((uint32_t)v << (n & 31)); }
/** `(v << 16) >> 16`. */
static int32_t s16(int64_t v) { return (int16_t)(uint16_t)(uint64_t)v; }
/** Math.floor(a / b) for whole numbers. */
static int64_t floorDiv(int64_t a, int64_t b) {
    int64_t q = a / b;
    return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}
static int64_t clamp(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int64_t absolute(int64_t v) { return v < 0 ? -v : v; }

// ---- the sound archive (.sdat): its sequence archives, banks with their wave archives, and players ----

static uint32_t sd8(uint64_t at) { return at < S.size ? S.sdat[at] : 0; }
static uint32_t sd16(uint64_t at) { return sd8(at) | (sd8(at + 1) << 8); }
static uint32_t sd32(uint64_t at) { return sd16(at) | (sd16(at + 2) << 16); }
static uint32_t f8(File f, uint64_t at) { return at < f.size ? S.sdat[f.start + at] : 0; }
static uint32_t f16(File f, uint64_t at) { return f8(f, at) | (f8(f, at + 1) << 8); }
static uint32_t f32(File f, uint64_t at) { return f16(f, at) | (f16(f, at + 2) << 16); }

/** Where record `i` of one kind (1 sequence archives, 2 banks, 3 wave archives, 4 players) is, or 0. */
static uint64_t record(int kind, int64_t i) {
    uint64_t table = (uint64_t)S.info + sd32((uint64_t)S.info + 8 + (uint64_t)kind * 4);
    uint32_t p;
    if (i < 0 || (uint64_t)i >= sd32(table)) return 0;
    p = sd32(table + 4 + (uint64_t)i * 4);
    return p ? (uint64_t)S.info + p : 0;
}

/** File `id` of the archive, cut to what the archive holds. */
static File file(uint32_t id) {
    uint64_t start = sd32((uint64_t)S.fat + 12 + (uint64_t)id * 16);
    uint64_t end = start + sd32((uint64_t)S.fat + 16 + (uint64_t)id * 16);
    File f;
    if (start > S.size) start = S.size;
    if (end > S.size) end = S.size;
    f.start = (uint32_t)start;
    f.size = (uint32_t)(end - start);
    return f;
}

/** Wave `i` of wave archive `n`. */
static int waveArcWave(uint32_t n, uint32_t i, Wave *wave) {
    uint64_t r = record(3, n), w, data;
    File f;
    if (!r) return 0;
    f = file(sd32(r) & 0xFFFFFF);
    if (i >= f32(f, 0x38)) return 0;
    w = f32(f, 0x3C + (uint64_t)i * 4);
    // SNDWaveParam: format, loop, rate, timer, loop start and length in words; the samples follow
    wave->format = (int32_t)f8(f, w);
    wave->loop = (int32_t)f8(f, w + 1);
    wave->timer = (int32_t)f16(f, w + 4);
    wave->loopStart = (int32_t)f16(f, w + 6);
    wave->loopLen = f32(f, w + 8);
    data = w + 12 > f.size ? f.size : w + 12;
    wave->data = f.start + (uint32_t)data;
    wave->dataLen = f.size - (uint32_t)data;
    return 1;
}

static void bankOpen(Bank *bank, int32_t n) {
    uint64_t r = record(2, n);
    int k;
    bank->valid = 0;
    if (!r) return;
    bank->valid = 1;
    bank->f = file(sd32(r));
    for (k = 0; k < 4; k++) bank->arcs[k] = (uint16_t)sd16(r + 4 + (uint64_t)k * 2);
}

static void instParam(const Bank *bank, int32_t type, uint64_t p, Inst *inst) {
    File f = bank->f;
    inst->type = type;
    inst->wave0 = (int32_t)f16(f, p);
    inst->wave1 = (int32_t)f16(f, p + 2);
    inst->key = (int32_t)f8(f, p + 4);
    inst->attack = (int32_t)f8(f, p + 5);
    inst->decay = (int32_t)f8(f, p + 6);
    inst->sustain = (int32_t)f8(f, p + 7);
    inst->release = (int32_t)f8(f, p + 8);
    inst->pan = (int32_t)f8(f, p + 9);
}

/** SND_ReadInstData: a program's instrument, or for a drum set or key split the one for this key. */
static int bankInst(const Bank *bank, int32_t program, int32_t key, Inst *inst) {
    File f = bank->f;
    uint32_t word, type;
    uint64_t p, e;
    if (program < 0 || (uint32_t)program >= f32(f, 0x38)) return 0;
    word = f32(f, 0x3C + (uint64_t)program * 4);
    type = word & 0xFF;
    p = word >> 8;
    if (type >= INST_PCM && type <= 5) { instParam(bank, (int32_t)type, p, inst); return 1; }
    if (type == INST_DRUMSET) {
        int32_t min = (int32_t)f8(f, p), max = (int32_t)f8(f, p + 1);
        if (key < min || key > max) return 0;
        e = p + 2 + (uint64_t)(key - min) * 12;
        instParam(bank, (int32_t)f8(f, e), e + 2, inst);
        return 1;
    }
    if (type == INST_KEYSPLIT) {
        uint32_t i = 0;
        while (key > (int32_t)f8(f, p + i)) if (++i >= 8) return 0;
        e = p + 8 + (uint64_t)i * 12;
        instParam(bank, (int32_t)f8(f, e), e + 2, inst);
        return 1;
    }
    return 0;
}

/** Wave `i` of the bank's wave archive `arc`. */
static int bankWave(const Bank *bank, int32_t arc, int32_t i, Wave *wave) {
    uint32_t n;
    if (arc < 0 || arc >= 4) return 0;
    n = bank->arcs[arc];
    if (n == 0xFFFF) return 0;
    return waveArcWave(n, (uint32_t)i, wave);
}

/** A sequence archive's sound `index`: its data and where it starts, its bank, volume, priorities, player. */
static int seqArcSound(int32_t arcNo, int32_t index, SeqSound *sound) {
    uint64_t r = record(1, arcNo), e;
    File f;
    uint32_t data, offset;
    if (!r) return 0;
    f = file(sd32(r));
    data = f32(f, 0x18);
    if (index < 0 || (uint32_t)index >= f32(f, 0x1C)) return 0;
    e = 0x20 + (uint64_t)index * 12;
    if (e + 12 > f.size) return 0;
    offset = f32(f, e);
    if (offset == 0xFFFFFFFF) return 0;
    sound->data = f;
    sound->base = data;
    sound->start = (int64_t)data + offset;
    sound->bank = (int32_t)f16(f, e + 4);
    sound->volume = (int32_t)f8(f, e + 6);
    sound->channelPrio = (int32_t)f8(f, e + 7);
    sound->playerPrio = (int32_t)f8(f, e + 8);
    sound->playerNo = (int32_t)f8(f, e + 9);
    return 1;
}

/** How many sequences the archive's player `n` may hold. */
static int32_t archivePlayerSeqMax(int32_t n) {
    uint64_t r = record(4, n);
    return r ? (int32_t)sd8(r) : 0;
}

// ---- the hardware (melonDS SPUChannel) ----

/** A byte of the channel's samples, zero outside them. */
static int32_t hwData(const Hardware *h, int64_t i) {
    return i >= 0 && (uint64_t)i < h->dataLen ? S.sdat[h->data + (uint32_t)i] : 0;
}

// SOUNDxCNT's volume, divider and pan
static void hwSetVolume(Hardware *h, int32_t vol, int32_t div) { h->volume = vol == 127 ? 128 : vol; h->shift = DIV_SHIFT[div & 3]; }
static void hwSetPan(Hardware *h, int32_t pan) { h->pan = pan == 127 ? 128 : pan; }
static void hwSetTimer(Hardware *h, int32_t t) { h->reload = (0x10000 - t) & 0xFFFF; }
static void hwSetup(Hardware *h, int32_t format, int32_t vol, int32_t div, int32_t timer, int32_t pan) {
    h->on = 0;
    h->format = format;
    hwSetVolume(h, vol, div);
    hwSetPan(h, pan);
    hwSetTimer(h, timer);
}
static void hwStart(Hardware *h) { if (!h->on) { h->on = 1; h->keyOn = 1; } }
static void hwEnd(Hardware *h) { h->sample = 0; h->on = 0; }

/** The channel's next sample, at its timer's overflow. */
static void hwNext(Hardware *h, int num) {
    switch (h->format) {
    case 0:   // 8-bit PCM
        if (++h->pos < 0) return;
        if (h->pos >= h->loopPos + h->length) {
            if (h->repeat & 1) h->pos = h->loopPos;
            else if (h->repeat & 2) { hwEnd(h); return; }
        }
        h->sample = (int8_t)(uint8_t)hwData(h, h->pos) * 256;
        return;
    case 1:   // 16-bit PCM
        if (++h->pos < 0) return;
        if (shl32(h->pos, 1) >= h->loopPos + h->length) {
            if (h->repeat & 1) h->pos = h->loopPos >> 1;
            else if (h->repeat & 2) { hwEnd(h); return; }
        }
        h->sample = s16(hwData(h, (int64_t)h->pos * 2) | (hwData(h, (int64_t)h->pos * 2 + 1) << 8));
        return;
    case 2:   // IMA-ADPCM: a header word, then a nibble a sample
        if (++h->pos < 8) {
            if (h->pos == 0) {
                h->adpcm = s16(hwData(h, 0) | (hwData(h, 1) << 8));
                h->index = hwData(h, 2) & 0x7F;
                if (h->index > 88) h->index = 88;
                h->adpcmLoop = h->adpcm;
                h->indexLoop = h->index;
            }
            return;
        }
        if ((h->pos >> 1) >= h->loopPos + h->length) {
            if (h->repeat & 1) {
                h->pos = shl32(h->loopPos, 1);
                h->adpcm = h->adpcmLoop;
                h->index = h->indexLoop;
                h->byte = hwData(h, h->pos >> 1);
            } else if (h->repeat & 2) { hwEnd(h); return; }
        } else {
            int32_t step, diff;
            h->byte = h->pos & 1 ? h->byte >> 4 : hwData(h, h->pos >> 1);
            step = ADPCM_STEP[h->index];
            diff = step >> 3;
            if (h->byte & 1) diff += step >> 2;
            if (h->byte & 2) diff += step >> 1;
            if (h->byte & 4) diff += step;
            if (h->byte & 8) { h->adpcm -= diff; if (h->adpcm < -0x7FFF) h->adpcm = -0x7FFF; }
            else { h->adpcm += diff; if (h->adpcm > 0x7FFF) h->adpcm = 0x7FFF; }
            h->index = (int32_t)clamp(h->index + ADPCM_INDEX[h->byte & 7], 0, 88);
            if (h->pos == shl32(h->loopPos, 1)) { h->adpcmLoop = h->adpcm; h->indexLoop = h->index; }
        }
        h->sample = h->adpcm;
        return;
    default:
        if (num >= 14) {   // noise
            if (h->noise & 1) { h->noise = (h->noise >> 1) ^ 0x6000; h->sample = -0x7FFF; }
            else { h->noise >>= 1; h->sample = 0x7FFF; }
        } else if (num >= 8) {   // the hardware's square waves, by duty (melonDS PSGTable)
            int32_t i;
            h->pos = wrap32((int64_t)h->pos + 1);
            i = h->pos & 7;
            // a duty the hardware does not have stays silent
            h->sample = h->duty < 0 || h->duty > 7 ? 0 : (h->duty < 7 && i >= 7 - h->duty ? 0x7FFF : -0x7FFF);
        }
    }
}

/** Runs the channel for `cycles` and gives its output. */
static int32_t hwRun(Hardware *h, int num, int32_t cycles) {
    if (!h->on) return 0;
    if (h->format < 3 && h->length + h->loopPos < 16) return 0;
    if (h->keyOn) {
        h->keyOn = 0;
        h->timer = h->reload;
        h->pos = h->format == 3 ? -1 : -3;
        h->noise = 0x7FFF;
        h->sample = 0;
    }
    h->timer += cycles;
    while (h->timer >= 0x10000) {
        h->timer = h->reload + (h->timer - 0x10000);
        hwNext(h, num);
        if (!h->on) break;
    }
    return h->sample * (1 << h->shift) * h->volume;
}

// ---- channels (NitroSDK SND_ExChannel*) ----

static void lfoParam(Lfo *l) {
    l->target = LFO_PITCH; l->speed = 16; l->depth = 0; l->range = 1; l->delay = 0; l->delayCounter = 0; l->counter = 0;
}

static uint32_t calcRandom(void) {
    S.random = S.random * 1664525u + 1013904223u;
    return S.random >> 16;
}

/** The SDK's square-of-decibel table, zero outside it. */
static int32_t dBsq(int64_t i) { return i >= 0 && i < 128 ? S.dBsq[i] : 0; }

static void setAttack(Channel *ch, int32_t a) {
    if (a < 109) ch->attack = 255 - a;
    else ch->attack = 127 - a >= 0 && 127 - a < 19 ? S.attackTable[127 - a] : 0;
}
static int32_t rate7(int32_t x) {
    return x == 127 ? 0xFFFF : x == 126 ? 0x3C00 : x < 50 ? wrap32((int64_t)x * 2 + 1) : 0x1E00 / wrap32(126 - (int64_t)x);
}
static void setDecay(Channel *ch, int32_t d) { ch->decay = rate7(d); }
static void setSustain(Channel *ch, int32_t s) { ch->sustain = s; }
static void setRelease(Channel *ch, int32_t r) { ch->release = rate7(r); }

static int32_t sinIdx(int32_t i) {
    if (i < 0) return 0;
    if (i < 32) return S.sine[i];
    if (i < 64) return S.sine[32 - (i - 32)];
    if (i < 96) return -(int32_t)S.sine[i - 64];
    if (i < 128) return -(int32_t)S.sine[32 - (i - 96)];
    return 0;
}

static int32_t calcTimer(int32_t timer, int64_t pitch) {
    int64_t p = -pitch, octave = floorDiv(p, 768), shift;
    uint64_t result;
    p -= octave * 768;
    result = ((uint64_t)PITCH[p] + 0x10000) * (uint64_t)(uint32_t)timer;
    shift = octave - 16;
    if (shift <= 0) result = -shift >= 64 ? 0 : result >> -shift;
    else if (shift < 32) {
        if (result >= ((uint64_t)1 << (32 - shift))) return 0xFFFF;
        result <<= shift;
    } else return 0x10;
    return (int32_t)clamp((int64_t)result, 0x10, 0xFFFF);
}

static int32_t channelVolume(int64_t dB) {
    int32_t div;
    dB = clamp(dB, -723, 0);
    div = dB < -240 ? 3 : dB < -120 ? 2 : dB < -60 ? 1 : 0;
    return VOLUME[dB + 723] | (div << 8);
}

static void freeChannel(Channel *ch) { ch->track = -1; }

/** A channel the track no longer drives: finished (free for any use) or dropped for another note. */
static void leaveTrack(Channel *ch, int status) {
    int32_t t = ch->track;
    if (status == FINISH) { ch->prio = 0; freeChannel(ch); }
    if (t >= 0) {
        Track *track = &S.tracks[t];
        int32_t id = (int32_t)(ch - S.channels), at = track->channelCount - 1, i;
        for (i = 0; i < track->channelCount; i++) if (track->channels[i] == id) { at = i; break; }
        if (at < 0) return;
        for (i = at; i + 1 < track->channelCount; i++) track->channels[i] = track->channels[i + 1];
        track->channelCount--;
    }
}
static void finish(Channel *ch) {
    if (ch->track >= 0) leaveTrack(ch, FINISH);
    else ch->prio = 0;
}

static int32_t loudness(const Channel *c) { return ((c->volume & 0xFF) << 4) >> VOLUME_SHIFT[(c->volume >> 8) & 3]; }

/** SND_AllocExChannel: the free or least important allowed channel, the quieter one of two equals. */
static Channel *allocChannel(int32_t mask, int32_t prio, int32_t track) {
    Channel *best = 0;
    int k;
    for (k = 0; k < CHANNELS; k++) {
        int n = ALLOC_ORDER[k];
        Channel *c = &S.channels[n];
        if (!(mask & (1 << n))) continue;
        if (!best) { best = c; continue; }
        if (c->prio > best->prio) continue;
        if (c->prio != best->prio || loudness(best) > loudness(c)) best = c;
    }
    if (!best || prio < best->prio) return 0;
    if (best->track >= 0) leaveTrack(best, DROP);
    best->sync = SYNC_STOP;
    best->active = 0;
    best->track = track; best->length = 0; best->prio = prio; best->volume = 127; best->start = 0;
    best->autoSweep = 1; best->key = 60; best->rootKey = 60; best->velocity = 127;
    best->initPan = 0; best->userDecay = 0; best->userDecay2 = 0; best->userPitch = 0; best->userPan = 0;
    best->panRange = 127; best->sweepPitch = 0; best->sweepLength = 0; best->sweepCounter = 0;
    lfoParam(&best->lfo);
    setAttack(best, 127); setDecay(best, 127); setSustain(best, 127); setRelease(best, 127);
    return best;
}

/** SND_NoteOn */
static int noteOn(Channel *ch, int32_t key, int32_t velocity, int32_t length, const Bank *bank, const Inst *inst) {
    if (inst->type == INST_PCM) {
        Wave wave;
        if (!bankWave(bank, inst->wave1, inst->wave0, &wave)) return 0;
        ch->type = PCM; ch->wave = wave; ch->waveTimer = wave.timer;
    } else if (inst->type == INST_PSG) {
        ch->type = PSG; ch->duty = inst->wave0; ch->waveTimer = PSG_TIMER;
    } else if (inst->type == INST_NOISE) {
        ch->type = NOISE; ch->waveTimer = PSG_TIMER;
    } else return 0;
    ch->envelope = -92544; ch->envStatus = ATTACK; ch->length = length;
    ch->lfo.counter = 0; ch->lfo.delayCounter = 0;
    ch->start = 1; ch->active = 1;
    ch->key = key; ch->rootKey = inst->key; ch->velocity = velocity;
    setAttack(ch, inst->attack); setDecay(ch, inst->decay); setSustain(ch, inst->sustain); setRelease(ch, inst->release);
    ch->initPan = inst->pan - 64;
    return 1;
}

static int32_t envelope(Channel *ch, int update) {
    if (update) {
        if (ch->envStatus == ATTACK) {
            ch->envelope = -floorDiv(-ch->envelope * ch->attack, 256);
            if (ch->envelope == 0) ch->envStatus = DECAY;
        } else if (ch->envStatus == DECAY) {
            int32_t sustain = shl32(dBsq(ch->sustain), 7);
            ch->envelope -= ch->decay;
            if (ch->envelope <= sustain) { ch->envelope = sustain; ch->envStatus = SUSTAIN; }
        } else if (ch->envStatus == RELEASE) ch->envelope -= ch->release;
    }
    return wrap32(ch->envelope) >> 7;
}

static int64_t sweep(Channel *ch, int update) {
    int64_t result;
    if (ch->sweepPitch == 0 || ch->sweepCounter >= ch->sweepLength) return 0;
    result = (int64_t)ch->sweepPitch * ((int64_t)ch->sweepLength - ch->sweepCounter) / ch->sweepLength;
    if (update && ch->autoSweep) ch->sweepCounter++;
    return result;
}

/** The LFO's value before this frame's step. */
static int64_t lfo(Channel *ch, int update) {
    Lfo *l = &ch->lfo;
    int64_t value = 0;
    if (l->depth != 0 && l->delayCounter >= l->delay) value = (int64_t)sinIdx(l->counter >> 8) * l->depth * l->range;
    if (value != 0) value = floorDiv(l->target == LFO_VOLUME ? value * 60 : value * 64, 16384);
    if (update) {
        if (l->delayCounter < l->delay) l->delayCounter++;
        else {
            int32_t sum = wrap32((int64_t)l->counter + shl32(l->speed, 6));
            l->counter = (sum & 0xFF) | shl32((sum >> 8) % 128, 8);
        }
    }
    return value;
}

/** SND_ExChannelMain: each channel's volume, timer and pan for the hardware, marked for the next frame. */
static void exChannelMain(int update) {
    int id;
    for (id = 0; id < CHANNELS; id++) {
        Channel *ch = &S.channels[id];
        int64_t vol, pitch, mod, pan;
        int32_t volume, timer;
        if (!ch->active) continue;
        if (ch->start) { ch->sync |= SYNC_START; ch->start = 0; }
        else if (!S.hw[id].on) { finish(ch); ch->volume = 0; ch->active = 0; continue; }
        vol = dBsq(ch->velocity);
        pitch = ((int64_t)ch->key - ch->rootKey) * 64;
        vol += envelope(ch, update);
        pitch += sweep(ch, update);
        vol += (int64_t)ch->userDecay + ch->userDecay2;
        pitch += ch->userPitch;
        mod = lfo(ch, update);
        pan = ch->initPan;
        if (ch->panRange != 127) pan = wrap32(pan * ch->panRange + 0x40) >> 7;
        pan += ch->userPan;
        if (ch->lfo.target == LFO_VOLUME) { if (vol > -0x8000) vol += mod; }
        else if (ch->lfo.target == LFO_PAN) pan += mod;
        else pitch += mod;
        if (ch->envStatus == RELEASE && vol <= -723) {
            ch->sync = SYNC_STOP;
            finish(ch);
            ch->volume = 0;
            ch->active = 0;
            continue;
        }
        volume = channelVolume(vol);
        timer = calcTimer(ch->waveTimer, pitch);
        if (ch->type == PSG) timer &= 0xFFFC;
        pan = clamp(pan + 64, 0, 127);
        if (volume != ch->volume) { ch->volume = volume; ch->sync |= SYNC_VOLUME; }
        if (timer != ch->timer) { ch->timer = timer; ch->sync |= SYNC_TIMER; }
        if (pan != ch->pan) { ch->pan = (int32_t)pan; ch->sync |= SYNC_PAN; }
    }
}

/** SND_UpdateExChannel: last frame's settings to the hardware, the new notes started together. */
static void updateExChannels(void) {
    int id;
    for (id = 0; id < CHANNELS; id++) {
        Channel *ch = &S.channels[id];
        Hardware *h = &S.hw[id];
        int32_t vol = ch->volume & 0xFF, div = ch->volume >> 8;
        if (!ch->sync) continue;
        if (ch->sync & SYNC_STOP) h->on = 0;
        if (ch->sync & SYNC_START) {
            if (ch->type == PCM) {
                const Wave *w = &ch->wave;
                hwSetup(h, w->format, vol, div, ch->timer, ch->pan);
                h->data = w->data; h->dataLen = w->dataLen;
                h->repeat = w->loop ? 1 : 2;
                h->loopPos = w->loopStart << 2;
                h->length = (int32_t)((w->loopLen & 0x1FFFFF) << 2);
            } else {
                hwSetup(h, 3, vol, div, ch->timer, ch->pan);
                h->duty = ch->duty;
            }
        } else {
            if (ch->sync & SYNC_TIMER) hwSetTimer(h, ch->timer);
            if (ch->sync & SYNC_VOLUME) hwSetVolume(h, vol, div);
            if (ch->sync & SYNC_PAN) hwSetPan(h, ch->pan);
        }
    }
    for (id = 0; id < CHANNELS; id++) {
        Channel *ch = &S.channels[id];
        if (ch->sync & SYNC_START) hwStart(&S.hw[id]);
        ch->sync = 0;
    }
}

// ---- the sequencer (NitroSDK SND_Seq*) ----

/** A track from the pool, or -1; the callers look at tracksFree first, as the JavaScript does. */
static int32_t newTrack(File data, uint32_t base, int64_t start) {
    int32_t i;
    Track *t;
    for (i = 0; i < TRACKS; i++) if (!S.tracks[i].used) break;
    if (i >= TRACKS) return -1;
    S.tracksFree--;
    t = &S.tracks[i];
    t->used = 1;
    t->data = data; t->base = base; t->cur = start;
    t->noteWait = 1; t->muted = 0; t->tie = 0; t->noteFinishWait = 0; t->portamento = 0;
    t->cmp = 1; t->channelMask = 0xFFFF; t->depth = 0; t->program = 0; t->prio = 64; t->volume = 127; t->volume2 = 127;
    t->extFader = 0; t->pan = 0; t->extPan = 0; t->pitchBend = 0; t->extPitch = 0;
    t->attack = 0xFF; t->decay = 0xFF; t->sustain = 0xFF; t->release = 0xFF;
    t->panRange = 127; t->bendRange = 2; t->portaKey = 60; t->portaTime = 0; t->sweepPitch = 0; t->transpose = 0;
    lfoParam(&t->mod);
    t->wait = 0; t->channelCount = 0;
    return i;
}

/** TrackUpdateChannel: the track's volume, pitch, pan and LFO onto its notes; a note whose length ran out is let go. */
static void updateTrackChannels(Track *track, Player *player, int release) {
    int64_t vol = (int64_t)dBsq(track->volume) + dBsq(track->volume2) + dBsq(player->volume);
    int64_t fader = (int64_t)track->extFader + player->extFader;
    int64_t pitch = (int64_t)(wrap32((int64_t)track->pitchBend * shl32(track->bendRange, 6)) >> 7) + track->extPitch;
    int64_t pan = track->pan;
    int i;
    if (vol < -0x8000) vol = -0x8000;
    if (fader < -0x8000) fader = -0x8000;
    if (track->panRange != 127) pan = wrap32(pan * track->panRange + 0x40) >> 7;
    pan += track->extPan;
    for (i = 0; i < track->channelCount; i++) {
        Channel *ch = &S.channels[track->channels[i]];
        ch->userDecay2 = (int32_t)fader;
        if (ch->envStatus == RELEASE) continue;
        ch->userDecay = (int32_t)vol;
        ch->userPitch = wrap32(pitch);
        ch->userPan = wrap32(pan);
        ch->panRange = track->panRange;
        ch->lfo.target = track->mod.target; ch->lfo.speed = track->mod.speed; ch->lfo.depth = track->mod.depth;
        ch->lfo.range = track->mod.range; ch->lfo.delay = track->mod.delay;
        if (ch->length == 0 && release) { ch->prio = 1; ch->envStatus = RELEASE; }
    }
}

static void releaseChannels(Track *track, Player *player, int32_t release) {
    int i;
    updateTrackChannels(track, player, 0);
    for (i = 0; i < track->channelCount; i++) {
        Channel *ch = &S.channels[track->channels[i]];
        if (!ch->active) continue;
        if (release >= 0) setRelease(ch, release & 0xFF);
        ch->prio = 1;
        ch->envStatus = RELEASE;
    }
}
static void freeChannels(Track *track) {
    int i;
    for (i = 0; i < track->channelCount; i++) freeChannel(&S.channels[track->channels[i]]);
    track->channelCount = 0;
}
static void stopTrack(Player *player, int i) {
    int32_t t = player->tracks[i];
    if (t < 0) return;
    releaseChannels(&S.tracks[t], player, -1);
    freeChannels(&S.tracks[t]);
    S.tracks[t].used = 0;
    player->tracks[i] = -1;
    S.tracksFree++;
}
static void stopPlayer(Player *player) {
    int i;
    for (i = 0; i < PLAYER_TRACKS; i++) stopTrack(player, i);
    player->active = 0;
}

static void playNote(Track *track, Player *player, int32_t key, int32_t velocity, int32_t length) {
    Channel *ch = 0;
    if (track->tie) {
        if (track->channelCount) ch = &S.channels[track->channels[0]];
        if (ch) { ch->key = key; ch->velocity = velocity; }
    }
    if (!ch) {
        Inst inst;
        int32_t allowed;
        int i;
        if (!player->bank.valid || !bankInst(&player->bank, track->program, key, &inst)) return;
        allowed = inst.type == INST_PCM || inst.type == 4 ? 0xFFFF : inst.type == INST_PSG ? 0x3F00 : inst.type == INST_NOISE ? 0xC000 : 0;
        if (!allowed) return;
        ch = allocChannel(allowed & track->channelMask, wrap32((int64_t)player->prio + track->prio), (int32_t)(track - S.tracks));
        if (!ch) return;
        if (track->tie) length = -1;
        if (!noteOn(ch, key, velocity, length, &player->bank, &inst)) { ch->prio = 0; freeChannel(ch); return; }
        if (track->channelCount >= CHANNELS) { ch->prio = 0; freeChannel(ch); return; }
        for (i = track->channelCount; i > 0; i--) track->channels[i] = track->channels[i - 1];
        track->channels[0] = (uint8_t)(ch - S.channels);
        track->channelCount++;
    }
    if (track->attack != 0xFF) setAttack(ch, track->attack);
    if (track->decay != 0xFF) setDecay(ch, track->decay);
    if (track->sustain != 0xFF) setSustain(ch, track->sustain);
    if (track->release != 0xFF) setRelease(ch, track->release);
    ch->sweepPitch = track->sweepPitch;
    if (track->portamento) ch->sweepPitch = wrap32((int64_t)ch->sweepPitch + shl32(wrap32((int64_t)track->portaKey - key), 6));
    if (track->portaTime == 0) { ch->sweepLength = length; ch->autoSweep = 0; }
    else ch->sweepLength = wrap32((int64_t)track->portaTime * track->portaTime * absolute(ch->sweepPitch)) >> 11;
    ch->sweepCounter = 0;
}

/** A sequence's variable: the player's own sixteen, then the sixteen every player shares; 0 past those. */
static int16_t *variable(Player *player, int32_t n) {
    if (n < 16) return &player->vars[n];
    if (n < 32) return &S.globals[n - 16];
    return 0;
}

// a track's reads of its sequence, zero outside its data
static int32_t seqU8(Track *t) {
    int64_t at = t->cur++;
    return at >= 0 && (uint64_t)at < t->data.size ? S.sdat[t->data.start + (uint32_t)at] : 0;
}
static int32_t seqU16(Track *t) { int32_t lo = seqU8(t); return lo | (seqU8(t) << 8); }
static int32_t seqU24(Track *t) { int32_t lo = seqU16(t); return lo | (seqU8(t) << 16); }

static int32_t seqArg(Track *t, Player *player, int type) {
    if (type == ARG_U8) return seqU8(t);
    if (type == ARG_S16) return s16(seqU16(t));
    if (type == ARG_VARLEN) {
        int32_t v = 0, b;
        do { b = seqU8(t); v = shl32(v, 7) | (b & 0x7F); } while (b & 0x80);
        return v;
    }
    if (type == ARG_RANDOM) {
        int32_t lo = s16(seqU16(t)), hi = s16(seqU16(t));
        return lo + (wrap32((int64_t)calcRandom() * (hi - lo + 1)) >> 16);
    }
    {
        int16_t *ref = variable(player, seqU8(t));
        return ref ? *ref : 0;
    }
}

/** TrackStepTicks: one tick of a track; 0 once it reads the end of its sequence. */
static int stepTrack(Track *track, Player *player) {
    int i, steps = 0;
    for (i = 0; i < track->channelCount; i++) {
        Channel *ch = &S.channels[track->channels[i]];
        if (ch->length > 0) ch->length--;
        if (!ch->autoSweep && ch->sweepCounter < ch->sweepLength) ch->sweepCounter++;
    }
    if (track->noteFinishWait) {
        if (track->channelCount) return 1;
        track->noteFinishWait = 0;
    }
    if (track->wait > 0 && --track->wait > 0) return 1;
    while (track->wait == 0 && !track->noteFinishWait) {
        int32_t cmd, execute = 1;
        int type = ARG_NONE;
        // a track that runs off its data, or never waits, ends here instead of reading on for ever
        if (track->cur < 0 || (uint64_t)track->cur >= track->data.size || ++steps > STEP_LIMIT) return 0;
        cmd = seqU8(track);
        if (cmd == 0xA2) { cmd = seqU8(track); execute = track->cmp; }
        if (cmd == 0xA0) { cmd = seqU8(track); type = ARG_RANDOM; }
        if (cmd == 0xA1) { cmd = seqU8(track); type = ARG_VARIABLE; }
        if (cmd < 0x80) {   // a note: its velocity and length
            int32_t velocity = seqU8(track), length = seqArg(track, player, type == ARG_NONE ? ARG_VARLEN : type);
            int32_t key;
            if (!execute) continue;
            key = (int32_t)clamp((int64_t)cmd + track->transpose, 0, 127);
            if (!track->muted) playNote(track, player, key, velocity, length);
            track->portaKey = key;
            if (track->noteWait) { track->wait = length; if (length == 0) track->noteFinishWait = 1; }
            continue;
        }
        switch (cmd & 0xF0) {
        case 0x80: {
            int32_t v = seqArg(track, player, type == ARG_NONE ? ARG_VARLEN : type);
            if (!execute) break;
            if (cmd == 0x80) track->wait = v;
            else if (cmd == 0x81 && v < 0x10000) track->program = v;
            break;
        }
        case 0x90:
            if (cmd == 0x93) {   // open a track at an offset
                int32_t n = seqU8(track), off = seqU24(track);
                if (execute && n < PLAYER_TRACKS && player->tracks[n] >= 0) {
                    Track *other = &S.tracks[player->tracks[n]];
                    if (other != track) {
                        releaseChannels(other, player, -1); freeChannels(other);
                        other->cur = (int64_t)track->base + off;
                    }
                }
            } else if (cmd == 0x94) {
                int32_t off = seqU24(track);
                if (execute) track->cur = (int64_t)track->base + off;
            } else if (cmd == 0x95) {
                int32_t off = seqU24(track);
                if (execute && track->depth < 3) {
                    track->stack[track->depth] = track->cur; track->loops[track->depth] = 0; track->depth++;
                    track->cur = (int64_t)track->base + off;
                }
            }
            break;
        case 0xC0: case 0xD0: {
            int32_t v = seqArg(track, player, type == ARG_NONE ? ARG_U8 : type), s8;
            if (!execute) break;
            s8 = (int8_t)(uint8_t)(uint32_t)v;
            switch (cmd) {
            case 0xC0: track->pan = wrap32((int64_t)v - 64); break;
            case 0xC1: track->volume = v; break;
            case 0xC2: player->volume = v; break;
            case 0xC3: track->transpose = s8; break;
            case 0xC4: track->pitchBend = s8; break;
            case 0xC5: track->bendRange = v; break;
            case 0xC6: track->prio = v; break;
            case 0xC7: track->noteWait = (v & 1) == 1; break;
            case 0xC8: track->tie = (v & 1) == 1; releaseChannels(track, player, -1); freeChannels(track); break;
            case 0xC9: track->portaKey = wrap32((int64_t)v + track->transpose); track->portamento = 1; break;
            case 0xCA: track->mod.depth = v; break;
            case 0xCB: track->mod.speed = v; break;
            case 0xCC: track->mod.target = v; break;
            case 0xCD: track->mod.range = v; break;
            case 0xCE: track->portamento = (v & 1) == 1; break;
            case 0xCF: track->portaTime = v; break;
            case 0xD0: track->attack = v; break;
            case 0xD1: track->decay = v; break;
            case 0xD2: track->sustain = v; break;
            case 0xD3: track->release = v; break;
            case 0xD4:
                if (track->depth < 3) { track->stack[track->depth] = track->cur; track->loops[track->depth] = v; track->depth++; }
                break;
            case 0xD5: track->volume2 = v; break;
            case 0xD7:   // mute: off, no new notes, and also let go of the notes or stop them
                track->muted = v != 0;
                if (v == 2) releaseChannels(track, player, -1);
                else if (v == 3) { releaseChannels(track, player, 127); freeChannels(track); }
                break;
            }
            break;
        }
        case 0xE0: {
            int32_t v = seqArg(track, player, type == ARG_NONE ? ARG_S16 : type);
            if (!execute) break;
            if (cmd == 0xE0) track->mod.delay = v & 0xFFFF;
            else if (cmd == 0xE1) player->tempo = v;
            else if (cmd == 0xE3) track->sweepPitch = v;
            break;
        }
        case 0xB0: {   // the sequence's variables
            int16_t *ref = variable(player, seqU8(track));
            int32_t v = seqArg(track, player, type == ARG_NONE ? ARG_S16 : type), x;
            if (!execute || !ref) break;
            x = *ref;
            switch (cmd) {
            case 0xB0: *ref = (int16_t)s16(v); break;
            case 0xB1: *ref = (int16_t)s16((int64_t)x + v); break;
            case 0xB2: *ref = (int16_t)s16((int64_t)x - v); break;
            case 0xB3: *ref = (int16_t)s16((int64_t)x * v); break;
            case 0xB4: if (v != 0) *ref = (int16_t)s16((int64_t)x / v); break;
            case 0xB5: *ref = (int16_t)s16(v >= 0 ? shl32(x, v) : x >> ((0u - (uint32_t)v) & 31)); break;
            case 0xB6: {
                int32_t r = wrap32((int64_t)calcRandom() * (absolute(v) + 1)) >> 16;
                *ref = (int16_t)s16(v < 0 ? -(int64_t)r : r);
                break;
            }
            case 0xB8: track->cmp = x == v; break;
            case 0xB9: track->cmp = x >= v; break;
            case 0xBA: track->cmp = x > v; break;
            case 0xBB: track->cmp = x <= v; break;
            case 0xBC: track->cmp = x < v; break;
            case 0xBD: track->cmp = x != v; break;
            }
            break;
        }
        case 0xF0:
            if (cmd == 0xFC) {   // the end of a loop
                int32_t top, count;
                if (!execute || !track->depth) break;
                top = track->depth - 1;
                count = track->loops[top];
                if (count != 0 && (count = wrap32((int64_t)count - 1)) == 0) { track->depth--; break; }
                track->loops[top] = count;
                track->cur = track->stack[top];
            } else if (cmd == 0xFD) {
                if (execute && track->depth) track->cur = track->stack[--track->depth];
            } else if (cmd == 0xFE) seqU16(track);
            else if (cmd == 0xFF && execute) return 0;
            break;
        }
    }
    return 1;
}

static void seqMain(int update) {
    int n, i;
    for (n = 0; n < PLAYERS; n++) {
        Player *player = &S.players[n];
        if (!player->active || !player->prepared) continue;
        if (update && !player->paused) {
            int64_t ticks = 0, t;
            while (player->tempoCounter >= 240) { player->tempoCounter -= 240; ticks++; }
            for (t = 0; t < ticks; t++) {
                int playing = 0;
                for (i = 0; i < PLAYER_TRACKS; i++) {
                    Track *track;
                    if (player->tracks[i] < 0) continue;
                    track = &S.tracks[player->tracks[i]];
                    if (track->cur < 0) continue;
                    if (stepTrack(track, player)) playing = 1;
                    else stopTrack(player, i);
                }
                if (!playing) { stopPlayer(player); break; }
            }
            player->tempoCounter += wrap32((int64_t)player->tempo * player->tempoRatio) >> 8;
        }
        for (i = 0; i < PLAYER_TRACKS; i++) {
            if (player->tracks[i] >= 0) updateTrackChannels(&S.tracks[player->tracks[i]], player, 1);
        }
    }
}

/** SND_PrepareSeq and SND_StartPreparedSeq: a player's first track at the sound, more if it opens with 0xFE. */
static void startSeq(Player *player, const SeqSound *sound, int32_t bank) {
    int i;
    int32_t first;
    Track *t;
    if (player->active) stopPlayer(player);
    player->active = 1; player->prepared = 0; player->paused = 0; player->tempo = 120; player->tempoRatio = 256;
    player->tempoCounter = 240; player->volume = 127; player->extFader = 0; player->prio = 64;
    bankOpen(&player->bank, bank);
    for (i = 0; i < PLAYER_TRACKS; i++) player->tracks[i] = -1;
    for (i = 0; i < 16; i++) player->vars[i] = -1;
    if (S.tracksFree <= 0) return;
    first = newTrack(sound->data, sound->base, sound->start);
    if (first < 0) return;
    player->tracks[0] = (int8_t)first;
    t = &S.tracks[first];
    if (f8(sound->data, (uint64_t)t->cur) == 0xFE) {
        uint32_t mask = f8(sound->data, (uint64_t)t->cur + 1) | (f8(sound->data, (uint64_t)t->cur + 2) << 8), m;
        t->cur += 3;
        for (i = 1, m = mask >> 1; m; i++, m >>= 1) {
            if (!(m & 1)) continue;
            if (S.tracksFree <= 0) break;
            player->tracks[i] = (int8_t)newTrack(sound->data, sound->base, -1);   // idle until a track opens it
        }
    }
    player->prepared = 1;
}

static void stopSeqPlayer(int at) {
    int i;
    stopPlayer(&S.players[S.seqPlayers[at].player]);
    for (i = at; i + 1 < S.seqPlayerCount; i++) S.seqPlayers[i] = S.seqPlayers[i + 1];
    S.seqPlayerCount--;
}

/** The ARM9's decibel table, zero outside it. */
static int32_t decibel(int32_t v) { return S.decibel[clamp(v, 0, 127)]; }

/** NitroSystem's NNS_SndArcPlayerStartSeqArc, as Rush's PlaySfxEx calls it (its sound effect volume 127). */
static void startSeqArc(int32_t arcNo, int32_t index) {
    SeqSound sound;
    int i, mine = 0, firstMine = -1, at;
    int32_t prio, playerAt = -1;
    Player *player;
    if (!seqArcSound(arcNo, index, &sound)) return;
    for (i = S.seqPlayerCount - 1; i >= 0; i--) {
        if (!S.players[S.seqPlayers[i].player].active) {
            int k;
            for (k = i; k + 1 < S.seqPlayerCount; k++) S.seqPlayers[k] = S.seqPlayers[k + 1];
            S.seqPlayerCount--;
        }
    }
    prio = sound.playerPrio;
    for (i = 0; i < S.seqPlayerCount; i++) {
        if (S.seqPlayers[i].playerNo != sound.playerNo) continue;
        if (firstMine < 0) firstMine = i;
        mine++;
    }
    if (mine >= archivePlayerSeqMax(sound.playerNo)) {
        if (!mine || prio < S.seqPlayers[firstMine].prio) return;
        stopSeqPlayer(firstMine);
    }
    for (i = 0; i < PLAYERS; i++) if (!S.players[i].active) { playerAt = i; break; }
    if (playerAt < 0) {
        int lowest = 0;
        if (!S.seqPlayerCount) return;
        for (i = 1; i < S.seqPlayerCount; i++) if (S.seqPlayers[i].prio < S.seqPlayers[lowest].prio) lowest = i;
        if (prio < S.seqPlayers[lowest].prio) return;
        playerAt = S.seqPlayers[lowest].player;
        stopSeqPlayer(lowest);
    }
    if (S.seqPlayerCount >= PLAYERS) return;
    player = &S.players[playerAt];
    at = S.seqPlayerCount;
    for (i = 0; i < S.seqPlayerCount; i++) if (prio < S.seqPlayers[i].prio) { at = i; break; }
    for (i = S.seqPlayerCount; i > at; i--) S.seqPlayers[i] = S.seqPlayers[i - 1];
    S.seqPlayers[at].player = playerAt;
    S.seqPlayers[at].playerNo = sound.playerNo;
    S.seqPlayers[at].prio = prio;
    S.seqPlayerCount++;
    startSeq(player, &sound, sound.bank);
    player->prio = sound.channelPrio;
    player->extFader = (int32_t)clamp((int64_t)decibel(sound.volume) + decibel(127) + decibel(127) + decibel(127), -32768, 32767);
}

// ---- the sound thread and the mixer ----

static void soundFrame(void) {
    int i, count = S.commandCount;
    updateExChannels();
    S.commandCount = 0;
    for (i = 0; i < count; i++) startSeqArc(S.commands[i][0], S.commands[i][1]);
    seqMain(1);
    exChannelMain(1);
    calcRandom();
}

static void mix(void) {
    int64_t left = 0, right = 0;
    int i;
    for (i = 0; i < CHANNELS; i++) {
        Hardware *h = &S.hw[i];
        int64_t v;
        if (!h->on) continue;
        v = hwRun(h, i, MIX_CYCLES >> 1);
        left += floorDiv(v * (128 - h->pan), 1024);
        right += floorDiv(v * h->pan, 1024);
    }
    S.curL = (int32_t)clamp(wrap32(left) >> 8, -0x8000, 0x7FFF);   // the master volume, 127, mixes at full
    S.curR = (int32_t)clamp(wrap32(right) >> 8, -0x8000, 0x7FFF);
}

static void step(void) {
    while (S.nextFrame <= S.nextMix) { soundFrame(); S.nextFrame += FRAME_CYCLES; }
    mix();
    S.nextMix += MIX_CYCLES;
}

// ---- what the game calls ----

/** The first place in `bytes`, at steps of `width`, where `head` lies with room for `length` entries after it. */
static const uint8_t *findTable(const uint8_t *bytes, uint32_t size, const uint8_t *head, uint32_t headSize, uint32_t length, uint32_t width) {
    uint32_t at, k;
    if (!bytes) return 0;
    for (at = 0; (uint64_t)at + (uint64_t)length * width <= size; at += width) {
        for (k = 0; k < headSize; k++) if (bytes[at + k] != head[k]) break;
        if (k == headSize) return bytes + at;
    }
    return 0;
}

int rush_sound_find_tables(const uint8_t *arm7, uint32_t arm7Size, const uint8_t *arm9, uint32_t arm9Size, RushSoundTables *out) {
    // how each table starts, as bytes: -723, -722, -721, -651; 0, 6, 12, 19, 25, 31; 0, 1, 5, 14, 26, 38, 51, 63;
    // -723, -421, -361, -325
    static const uint8_t dBsqHead[8] = { 0x2D, 0xFD, 0x2E, 0xFD, 0x2F, 0xFD, 0x75, 0xFD };
    static const uint8_t sineHead[6] = { 0, 6, 12, 19, 25, 31 };
    static const uint8_t attackHead[8] = { 0, 1, 5, 14, 26, 38, 51, 63 };
    static const uint8_t decibelHead[8] = { 0x2D, 0xFD, 0x5B, 0xFE, 0x97, 0xFE, 0xBB, 0xFE };
    if (!out) return 0;
    out->dBsq = (const int16_t *)(const void *)findTable(arm7, arm7Size, dBsqHead, 8, 128, 2);
    out->sine = findTable(arm7, arm7Size, sineHead, 6, 33, 1);
    out->attack = findTable(arm7, arm7Size, attackHead, 8, 19, 1);
    out->decibel = (const int16_t *)(const void *)findTable(arm9, arm9Size, decibelHead, 8, 128, 2);
    return out->dBsq && out->sine && out->attack && out->decibel;
}

int rush_sound_open(const uint8_t *sdat, uint32_t size, const RushSoundTables *tables, int rate) {
    const uint8_t *dB, *decibels;
    int i;
    S.opened = 0;
    if (!sdat || !tables || !tables->dBsq || !tables->sine || !tables->attack || !tables->decibel || rate <= 0) return 0;
    if (size < 0x40 || sdat[0] != 'S' || sdat[1] != 'D' || sdat[2] != 'A' || sdat[3] != 'T') return 0;
    __builtin_memset(&S, 0, sizeof S);
    S.sdat = sdat;
    S.size = size;
    S.info = sd32(0x18);
    S.fat = sd32(0x20);
    if (S.info >= size || S.fat >= size) return 0;
    // the tables may lie at any address in the programs, so they are read a byte at a time
    dB = (const uint8_t *)(const void *)tables->dBsq;
    decibels = (const uint8_t *)(const void *)tables->decibel;
    for (i = 0; i < 128; i++) {
        S.dBsq[i] = (int16_t)(uint16_t)(dB[i * 2] | (dB[i * 2 + 1] << 8));
        S.decibel[i] = (int16_t)(uint16_t)(decibels[i * 2] | (decibels[i * 2 + 1] << 8));
    }
    for (i = 0; i < 33; i++) S.sine[i] = tables->sine[i];
    for (i = 0; i < 19; i++) S.attackTable[i] = tables->attack[i];
    for (i = 0; i < CHANNELS; i++) {
        Hardware *h = &S.hw[i];
        Channel *ch = &S.channels[i];
        h->shift = 4; h->pan = 64; h->noise = 0x7FFF;
        ch->type = PCM; ch->autoSweep = 1; ch->key = 60; ch->rootKey = 60; ch->velocity = 127; ch->panRange = 127;
        ch->envStatus = ATTACK; ch->track = -1;
        lfoParam(&ch->lfo);
    }
    for (i = 0; i < PLAYERS; i++) {
        int k;
        for (k = 0; k < PLAYER_TRACKS; k++) S.players[i].tracks[k] = -1;
    }
    for (i = 0; i < 16; i++) S.globals[i] = -1;
    S.tracksFree = TRACKS;
    S.random = 0x12345678;
    S.frac = 1;
    S.mixesPerSample = DS_HZ / rate / MIX_CYCLES;
    S.opened = 1;
    return 1;
}

/** Plays sound `index` of sequence archive `arc`, from the next sound frame. */
void rush_sound_start(int arc, int index) {
    if (!S.opened || S.commandCount >= COMMANDS) return;
    S.commands[S.commandCount][0] = arc;
    S.commands[S.commandCount][1] = index;
    S.commandCount++;
}

/** Adds the next samples to `left` and `right`, in [-1, 1] times `gain`. */
void rush_sound_render(float *left, float *right, int count, double gain) {
    double scale;
    int j;
    if (!S.opened) return;
    scale = gain / (S.mixesPerSample * FULL_SCALE);
    for (j = 0; j < count; j++) {
        double need = S.mixesPerSample, l = 0, r = 0;
        while (need > 1e-9) {
            double take;
            if (S.frac >= 1) { step(); S.frac -= 1; }
            take = 1 - S.frac < need ? 1 - S.frac : need;
            l += S.curL * take; r += S.curR * take;
            S.frac += take; need -= take;
        }
        left[j] = (float)((double)left[j] + l * scale);
        right[j] = (float)((double)right[j] + r * scale);
    }
}

#endif
