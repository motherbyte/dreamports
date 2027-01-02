// The m4a sound engine's part written in C, MusicPlayer2000, as SAT-R's decompilation writes it (NOTICE.md), with its
// build switches set for the Game Boy Advance. A game was given it already built, with old_agbcc -O2, as library.json
// says. The engine's own variables and tables are the game's, where its proof/libraries.json says its copy has them.
#include "m4a_internal.h"

// A word of the console's stack, `at` from here, that the stack's copy of the C can't give: one the function called next
// saves from a register the compiler made for itself, or a local the copy moves nowhere, as a macro names it
// (../../stack.h).
#ifdef M4A_TIMED
#include "stack.h"
#define M4A_SAVED(at, value) gba_stack_store((at), (uint32_t)(value), 4)
#else
#define M4A_SAVED(at, value)
#endif

#define BSS_CODE __attribute__((section(".bss.code")))

extern char SoundMainRAM_Buffer[0x400];

extern struct MP2KTrack gMPlayTrack_BGM[16];
extern struct MP2KTrack gMPlayTrack_SE1[16];
extern struct MP2KTrack gMPlayTrack_SE2[16];
extern struct MP2KTrack gMPlayTrack_SE3[16];

// TODO: convert sound_data to C
// const struct MusicPlayer gMPlayTable[] = {
//     { &gMPlayInfo_BGM, gMPlayTrack_BGM, 16 },
//     { &gMPlayInfo_SE1, gMPlayTrack_SE1, 16 },
//     { &gMPlayInfo_SE2, gMPlayTrack_SE2, 16 },
//     { &gMPlayInfo_SE3, gMPlayTrack_SE3, 16 },
// };

extern struct SoundMixerState gSoundInfo;
extern void *gMPlayJumpTable[36];
extern struct MixerSource gCgbChans[4];

// For some reason these were declared in this order
extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern u8 gMPlayMemAccArea[4 * sizeof(uintptr_t)];
extern struct MP2KPlayerState gMPlayInfo_SE3;

void MP2K_event_null(void); // not static as SAT-R has it, so the twin check can call it

u32 MidiKeyToFreq(struct WaveData *wav, u8 key, u8 fineAdjust)
{
    u32 val1;
    u32 val2;
    u32 fineAdjustShifted = fineAdjust << 24;
#ifdef MATCHING
    if (key > 178) {
        key = 178;
        fineAdjustShifted = 255 << 24;
    }

    val1 = gScaleTable[key];
    val1 = gFreqTable[val1 & 0xF] >> (val1 >> 4);

    val2 = gScaleTable[key + 1];
    val2 = gFreqTable[val2 & 0xF] >> (val2 >> 4);

    return umul3232H32(wav->freq, val1 + umul3232H32(val2 - val1, fineAdjustShifted));
#else
    u32 k = key;
    u32 s1, s2, diff;

    M4A_PLAY_TIME(MidiKeyToFreq, 0x0, 0xC, M4A_AT(MidiKeyToFreq, key > 178 ? 0xE : 0x14));
    if (key > 178) {
        key = 178;
        k = 178;
        fineAdjustShifted = 255 << 24;
        M4A_PLAY_TIME(MidiKeyToFreq, 0xE, 0x12, M4A_AT(MidiKeyToFreq, 0x14));
    }

    s1 = gScaleTable[key];
    val1 = gFreqTable[s1 & 0xF] >> (s1 >> 4);

    s2 = gScaleTable[key + 1];
    val2 = gFreqTable[s2 & 0xF] >> (s2 >> 4);

    diff = val2 - val1;
    M4A_PLAY_TIME(MidiKeyToFreq, 0x14, 0x4A, M4A_AT(umul3232H32, 0),
                  M4A_REACH(&gScaleTable[k]), M4A_REACH(&gFreqTable[s1 & 0xF]),
                  M4A_REACH(&gScaleTable[k + 1]), M4A_REACH(&gFreqTable[s2 & 0xF]),
                  M4A_REACH(&wav->freq));
    val2 = umul3232H32(diff, fineAdjustShifted);
    M4A_PLAY_TIME(MidiKeyToFreq, 0x4C, 0x54, M4A_AT(umul3232H32, 0));
    val1 = umul3232H32(wav->freq, val1 + val2);
    M4A_PLAY_TIME(MidiKeyToFreq, 0x56, 0x5A, M4A_BACK);
    return val1;
#endif
}

UNUSED static void UnusedFunc(void) { }

void MPlayContinue(struct MP2KPlayerState *mplayInfo)
{
    if (mplayInfo->lockStatus == ID_NUMBER) {
        mplayInfo->lockStatus++;
        mplayInfo->status &= ~MUSICPLAYER_STATUS_PAUSE;
        mplayInfo->lockStatus = ID_NUMBER;
    }
}

void MPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    if (mplayInfo->lockStatus == ID_NUMBER) {
        mplayInfo->lockStatus++;
        mplayInfo->fadeCounter = speed;
        mplayInfo->fadeInterval = speed;
        mplayInfo->fadeOV = (64 << FADE_VOL_SHIFT);
        mplayInfo->lockStatus = ID_NUMBER;
    }
}

void m4aSoundInit(void)
{
    s32 i;
    M4A_TIME(m4aSoundInit, 0x0, 0x10, M4A_AT(CpuSet, 0));
    CpuCopy32((void *)((s32)SoundMainRAM & ~1), SoundMainRAM_Buffer, sizeof(SoundMainRAM_Buffer));
    M4A_TIME(CpuSet, 0x2, 0x2, M4A_BACK);

    M4A_TIME(m4aSoundInit, 0x12, 0x16, M4A_AT(SoundInit, 0));
    SoundInit(&gSoundInfo);
    M4A_TIME(m4aSoundInit, 0x18, 0x1C, M4A_AT(MPlayExtender, 0));
    MPlayExtender(gCgbChans);
    M4A_TIME(m4aSoundInit, 0x1E, 0x22, M4A_AT(m4aSoundMode, 0));
    m4aSoundMode(DEFAULT_SOUND_MODE);

    for (i = 0; i < NUM_MUSIC_PLAYERS; i++) {
        struct MP2KPlayerState *mplayInfo = gMPlayTable[i].info;
#ifdef M4A_TIMED
        // the first turn has the count's test before it
        if (i == 0)
            M4A_TIME(m4aSoundInit, 0x24, 0x3C, M4A_AT(MPlayOpen, 0), M4A_ROM, M4A_ROM, M4A_ROM);
        else
            M4A_TIME(m4aSoundInit, 0x32, 0x3C, M4A_AT(MPlayOpen, 0), M4A_ROM, M4A_ROM, M4A_ROM);
#endif
        MPlayOpen(mplayInfo, gMPlayTable[i].track, gMPlayTable[i].numTracks);
        mplayInfo->checkSongPriority = gMPlayTable[i].unk_A;
        mplayInfo->memAccArea = gMPlayMemAccArea;
#ifdef M4A_TIMED
        if (i + 1 < NUM_MUSIC_PLAYERS)
            M4A_TIME(m4aSoundInit, 0x3E, 0x4C, M4A_AT(m4aSoundInit, 0x32), M4A_ROM, M4A_EW, M4A_EW);
        else
            M4A_TIME(m4aSoundInit, 0x3E, 0x52, M4A_BACK, M4A_ROM, M4A_EW, M4A_EW);
#endif
    }
}

void m4aSoundMain(void)
{
    M4A_TIME(m4aSoundMain, 0x0, 0x4, M4A_AT(SoundMain, 0));
    SoundMain();
    M4A_TIME(m4aSoundMain, 0x6, 0x8, M4A_BACK);
}

void m4aSongNumStart(u16 n)
{
    const struct MusicPlayer *mplayTable = gMPlayTable;
    const struct Song *songTable = gSongTable;
    const struct Song *song = &songTable[n];
    const struct MusicPlayer *mplay = &mplayTable[song->ms];

#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStart) && defined(ADDRESS_MPlayStart)
    M4A_TIME(m4aSongNumStart, 0x0, 0x1E, M4A_AT(MPlayStart, 0), M4A_ROM, M4A_ROM, M4A_ROM);
#endif
    MPlayStart(mplay->info, song->header);
#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStart) && defined(ADDRESS_MPlayStart)
    M4A_TIME(m4aSongNumStart, 0x20, 0x22, M4A_BACK);
#endif
}

void m4aSongNumStartOrChange(u16 n)
{
    const struct MusicPlayer *mplayTable = gMPlayTable;
    const struct Song *songTable = gSongTable;
    const struct Song *song = &songTable[n];
    const struct MusicPlayer *mplay = &mplayTable[song->ms];

#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStartOrChange) && defined(ADDRESS_MPlayStart)
    M4A_TIME(m4aSongNumStartOrChange, 0x0, 0x1E,
             M4A_AT(m4aSongNumStartOrChange, mplay->info->songHeader == song->header ? 0x34 : 0x20),
             M4A_ROM, M4A_ROM, M4A_REACH(mplay->info), M4A_ROM);
    if (mplay->info->songHeader != song->header) {
        M4A_TIME(m4aSongNumStartOrChange, 0x20, 0x26, M4A_AT(MPlayStart, 0));
    } else {
        M4A_TIME(m4aSongNumStartOrChange, 0x34, 0x3A,
                 M4A_AT(m4aSongNumStartOrChange, (mplay->info->status & MUSICPLAYER_STATUS_TRACK) == 0 ? 0x40 : 0x3C),
                 M4A_REACH(&mplay->info->status), M4A_REACH(&mplay->info->status));
        if (mplay->info->status & MUSICPLAYER_STATUS_TRACK)
            M4A_TIME(m4aSongNumStartOrChange, 0x3C, 0x3E,
                     M4A_AT(m4aSongNumStartOrChange, mplay->info->status & MUSICPLAYER_STATUS_PAUSE ? 0x40 : 0x48));
        if ((mplay->info->status & MUSICPLAYER_STATUS_TRACK) == 0 || (mplay->info->status & MUSICPLAYER_STATUS_PAUSE))
            M4A_TIME(m4aSongNumStartOrChange, 0x40, 0x46, M4A_AT(MPlayStart, 0));
    }
#endif
    if (mplay->info->songHeader != song->header) {
        MPlayStart(mplay->info, song->header);
    } else {
        if ((mplay->info->status & MUSICPLAYER_STATUS_TRACK) == 0 || (mplay->info->status & MUSICPLAYER_STATUS_PAUSE)) {
            MPlayStart(mplay->info, song->header);
        }
    }
#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStartOrChange) && defined(ADDRESS_MPlayStart)
    M4A_TIME(m4aSongNumStartOrChange, 0x48, 0x4A, M4A_BACK);
#endif
}

void m4aSongNumStartOrContinue(u16 n)
{
    const struct MusicPlayer *mplayTable = gMPlayTable;
    const struct Song *songTable = gSongTable;
    const struct Song *song = &songTable[n];
    const struct MusicPlayer *mplay = &mplayTable[song->ms];

    if (mplay->info->songHeader != song->header)
        MPlayStart(mplay->info, song->header);
    else if ((mplay->info->status & MUSICPLAYER_STATUS_TRACK) == 0)
        MPlayStart(mplay->info, song->header);
    else if (mplay->info->status & MUSICPLAYER_STATUS_PAUSE)
        MPlayContinue(mplay->info);
}

void m4aSongNumStop(u16 n)
{
    const struct MusicPlayer *mplayTable = gMPlayTable;
    const struct Song *songTable = gSongTable;
    const struct Song *song = &songTable[n];
    const struct MusicPlayer *mplay = &mplayTable[song->ms];

#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStop)
    M4A_TIME_WHEN(mplay->info->songHeader != song->header, m4aSongNumStop, 0x0, 0x1E,
                  M4A_AT(m4aSongNumStop, 0x26), M4A_ROM, M4A_ROM, M4A_REACH(mplay->info), M4A_ROM);
    M4A_TIME_WHEN(mplay->info->songHeader == song->header, m4aSongNumStop, 0x0, 0x1E,
                  M4A_AT(m4aSongNumStop, 0x20), M4A_ROM, M4A_ROM, M4A_REACH(mplay->info), M4A_ROM);
#endif
    if (mplay->info->songHeader == song->header) {
#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStop)
        M4A_TIME(m4aSongNumStop, 0x20, 0x24, M4A_AT(MPlayStop, 0));
#endif
        MPlayStop(mplay->info);
    }
#if defined(M4A_TIMED) && defined(ADDRESS_m4aSongNumStop)
    M4A_TIME(m4aSongNumStop, 0x26, 0x28, M4A_BACK);
#endif
}

void m4aSongNumContinue(u16 n)
{
    const struct MusicPlayer *mplayTable = gMPlayTable;
    const struct Song *songTable = gSongTable;
    const struct Song *song = &songTable[n];
    const struct MusicPlayer *mplay = &mplayTable[song->ms];

    if (mplay->info->songHeader == song->header)
        MPlayContinue(mplay->info);
}

void m4aMPlayAllStop(void)
{
    s32 i;

    // the players are counted down as the compiler has it, with none a path of its own
    M4A_TIME_WHEN(NUM_MUSIC_PLAYERS == 0, m4aMPlayAllStop, 0x0, 0xA, M4A_AT(m4aMPlayAllStop, 0x1E));
    M4A_TIME_WHEN(NUM_MUSIC_PLAYERS != 0, m4aMPlayAllStop, 0x0, 0xE, M4A_AT(m4aMPlayAllStop, 0x10));
    for (i = 0; i < NUM_MUSIC_PLAYERS; i++) {
        M4A_TIME(m4aMPlayAllStop, 0x10, 0x14, M4A_AT(MPlayStop, 0), M4A_REACH(&gMPlayTable[i].info));
        // the compiler's count of players left and its place in their table, in r4 and r5, which MPlayStop saves
        M4A_SAVED(-16, NUM_MUSIC_PLAYERS - i);
        M4A_SAVED(-12, gba_stack_address(M4A_REACH(&gMPlayTable[i])));
        MPlayStop(gMPlayTable[i].info);
        M4A_TIME(m4aMPlayAllStop, 0x16, 0x1C, M4A_AT(m4aMPlayAllStop, i + 1 < NUM_MUSIC_PLAYERS ? 0x10 : 0x1E));
    }
    M4A_TIME(m4aMPlayAllStop, 0x1E, 0x22, M4A_BACK);
}

void m4aMPlayContinue(struct MP2KPlayerState *mplayInfo) { MPlayContinue(mplayInfo); }

void m4aMPlayAllContinue(void)
{
    s32 i;

    for (i = 0; i < NUM_MUSIC_PLAYERS; i++)
        MPlayContinue(gMPlayTable[i].info);
}

void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed) { MPlayFadeOut(mplayInfo, speed); }

void m4aMPlayFadeOutTemporarily(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    if (mplayInfo->lockStatus == ID_NUMBER) {
        mplayInfo->lockStatus++;
        mplayInfo->fadeCounter = speed;
        mplayInfo->fadeInterval = speed;
        mplayInfo->fadeOV = (64 << FADE_VOL_SHIFT) | TEMPORARY_FADE;
        mplayInfo->lockStatus = ID_NUMBER;
    }
}

void m4aMPlayFadeIn(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    if (mplayInfo->lockStatus == ID_NUMBER) {
        mplayInfo->lockStatus++;
        mplayInfo->fadeCounter = speed;
        mplayInfo->fadeInterval = speed;
        mplayInfo->fadeOV = (0 << FADE_VOL_SHIFT) | FADE_IN;
        mplayInfo->status &= ~MUSICPLAYER_STATUS_PAUSE;
        mplayInfo->lockStatus = ID_NUMBER;
    }
}

#if defined(M4A_TIMED) && defined(ADDRESS_m4aMPlayImmInit)
#define IMM_INIT_TIME(from, to, next, ...) M4A_TIME(m4aMPlayImmInit, from, to, next, ##__VA_ARGS__)
#else
#define IMM_INIT_TIME(from, to, next, ...)
#endif

void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo)
{
    s32 trackCount = mplayInfo->trackCount;
    struct MP2KTrack *track = mplayInfo->tracks;

    // the first turn has the 128 it tests by set before it
    IMM_INIT_TIME(0x0, trackCount > 0 ? 0xA : 0x8, M4A_AT(m4aMPlayImmInit, trackCount > 0 ? 0xC : 0x42),
                  M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
    while (trackCount > 0) {
        IMM_INIT_TIME(0xC, 0x14, M4A_AT(m4aMPlayImmInit, (track->status & MPT_FLG_EXIST) ? 0x16 : 0x3A), M4A_REACH(track));
        if (track->status & MPT_FLG_EXIST) {
            IMM_INIT_TIME(0x16, 0x1E, M4A_AT(m4aMPlayImmInit, (track->status & MPT_FLG_START) ? 0x20 : 0x3A));
            if (track->status & MPT_FLG_START) {
                IMM_INIT_TIME(0x20, 0x24, M4A_AT(Clear64byte, 0));
                Clear64byte(track);
                track->status = MPT_FLG_EXIST;
                track->bendRange = 2;
                track->volPublic = 64;
                track->lfoSpeed = 22;
                track->voicegroup.type = 1;
                IMM_INIT_TIME(0x26, 0x38, M4A_AT(m4aMPlayImmInit, 0x3A), M4A_REACH(track), M4A_REACH(track),
                              M4A_REACH(track), M4A_REACH(track), M4A_REACH(track));
            }
        }

        trackCount--;
        track++;
        IMM_INIT_TIME(0x3A, 0x40, M4A_AT(m4aMPlayImmInit, trackCount > 0 ? 0xC : 0x42));
    }
    IMM_INIT_TIME(0x42, 0x46, M4A_BACK);
}

void MPlayExtender(struct MixerSource *cgbChans)
{
    struct SoundMixerState *soundInfo;
    u32 lockStatus;

    M4A_SET(REG_SOUNDCNT_X, SOUND_MASTER_ENABLE | SOUND_4_ON | SOUND_3_ON | SOUND_2_ON | SOUND_1_ON);
    M4A_SET(REG_SOUNDCNT_L, 0); // set master volume to zero
    M4A_SET(REG_NR12, 0x8);
    M4A_SET(REG_NR22, 0x8);
    M4A_SET(REG_NR42, 0x8);
    M4A_SET(REG_NR14, 0x80);
    M4A_SET(REG_NR24, 0x80);
    M4A_SET(REG_NR44, 0x80);
    M4A_SET(REG_NR30, 0);
    M4A_SET(REG_NR50, 0x77);


    soundInfo = SOUND_INFO_PTR;

    lockStatus = soundInfo->lockStatus;

    if (lockStatus != ID_NUMBER)
        return;

    soundInfo->lockStatus++;

    gMPlayJumpTable[8] = MP2K_event_memacc;
    gMPlayJumpTable[17] = MP2K_event_lfos;
    gMPlayJumpTable[19] = MP2K_event_mod;
    gMPlayJumpTable[28] = MP2K_event_xcmd;
    gMPlayJumpTable[29] = MP2K_event_endtie;
    gMPlayJumpTable[30] = SampleFreqSet;
    gMPlayJumpTable[31] = TrackStop;
    gMPlayJumpTable[32] = FadeOutBody;
    gMPlayJumpTable[33] = TrkVolPitSet;

    soundInfo->cgbChans = cgbChans;
    soundInfo->CgbSound = CgbSound;
    soundInfo->CgbOscOff = CgbOscOff;
    soundInfo->MidiKeyToCgbFreq = MidiKeyToCgbFreq;
    soundInfo->maxScanlines = MAX_LINES;

    M4A_TIME(MPlayExtender, 0x0, 0x90, M4A_AT(CpuSet, 0), 0x04000084, 0x04000080, 0x04000063, 0x04000069, 0x04000079,
             0x04000065, 0x0400006D, 0x0400007D, 0x04000070, 0x04000080, M4A_IW, M4A_EW, M4A_EW, M4A_EW, M4A_EW,
             M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW);
    CpuFill32(0, cgbChans, sizeof(struct MixerSource) * 4);
    M4A_TIME(CpuSet, 0x2, 0x2, M4A_BACK);

    cgbChans[0].type = 1;
    cgbChans[0].data.cgb.panMask = 0x11;
    cgbChans[1].type = 2;
    cgbChans[1].data.cgb.panMask = 0x22;
    cgbChans[2].type = 3;
    cgbChans[2].data.cgb.panMask = 0x44;
    cgbChans[3].type = 4;
    cgbChans[3].data.cgb.panMask = 0x88;

    soundInfo->lockStatus = lockStatus;
    M4A_TIME(MPlayExtender, 0x92, 0xC6, M4A_BACK, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW,
             M4A_EW);
}

// The BIOS's copy of its own table of the engine's commands. A Dreamport has no BIOS, so it stops there.
void MusicPlayerJumpTableCopy(void)
{
#ifdef MATCHING
    asm("swi 0x2A");
#else
    // dp:stop
    __builtin_trap();
#endif
}

void ClearChain(struct MixerSource *chan)
{
    void (*func)(void *) = *(&gMPlayJumpTable[34]);
    M4A_PLAY_TIME(ClearChain, 0x0, 0x8, M4A_AT(_call_via_r1, 0), M4A_REACH(&gMPlayJumpTable[34]));
    M4A_PLAY_TIME(_call_via_r1, 0x0, 0x0, M4A_REACH(func));
    func(chan);
    M4A_PLAY_TIME(ClearChain, 0xA, 0xC, M4A_BACK);
}

void Clear64byte(void *x)
{
    void (*func)(void *) = *(&gMPlayJumpTable[35]);
    // the call goes through the compiler's own bx to the table's 36th command, SoundMainBTM in the engine's table
    M4A_TIME(Clear64byte, 0x0, 0x8, M4A_AT(_call_via_r1, 0), M4A_EW);
    M4A_TIME(_call_via_r1, 0x0, 0x0, M4A_AT(SoundMainBTM, 0));
    func(x);
    M4A_TIME(Clear64byte, 0xA, 0xC, M4A_BACK);
}

void SoundInit(struct SoundMixerState *soundInfo)
{
    soundInfo->lockStatus = 0;
    if (REG_DMA1CNT & (DMA_REPEAT << 16))
        M4A_SET(REG_DMA1CNT, ((DMA_ENABLE | DMA_START_NOW | DMA_32BIT | DMA_SRC_INC | DMA_DEST_FIXED) << 16) | 4);
    else
        M4A_TIME(SoundInit, 0x0, 0x16, M4A_AT(SoundInit, 0x1C), M4A_EW, 0x040000C4);
    if (REG_DMA2CNT & (DMA_REPEAT << 16))
        M4A_SET(REG_DMA2CNT, ((DMA_ENABLE | DMA_START_NOW | DMA_32BIT | DMA_SRC_INC | DMA_DEST_FIXED) << 16) | 4);
    else
        M4A_TIME(SoundInit, 0x1C, 0x24, M4A_AT(SoundInit, 0x2A), 0x040000D0);
    M4A_SET(REG_DMA1CNT_H, DMA_32BIT);
    M4A_SET(REG_DMA2CNT_H, DMA_32BIT);
    M4A_SET(REG_SOUNDCNT_X, SOUND_MASTER_ENABLE | SOUND_4_ON | SOUND_3_ON | SOUND_2_ON | SOUND_1_ON);
    M4A_SET(REG_SOUNDCNT_H, SOUND_B_FIFO_RESET | SOUND_B_TIMER_0 | SOUND_B_LEFT_OUTPUT | SOUND_A_FIFO_RESET | SOUND_A_TIMER_0
        | SOUND_A_RIGHT_OUTPUT | SOUND_ALL_MIX_FULL);
    M4A_SET(REG_SOUNDBIAS_H, (REG_SOUNDBIAS_H & 0x3F) | 0x40);
    M4A_SET(REG_DMA1SAD, (intptr_t)soundInfo->pcmBuffer);
    M4A_SET(REG_DMA1DAD, (intptr_t)&REG_FIFO_A);
    M4A_SET(REG_DMA2SAD, (intptr_t)soundInfo->pcmBuffer + PCM_DMA_BUF_SIZE);
    M4A_SET(REG_DMA2DAD, (intptr_t)&REG_FIFO_B);

    SOUND_INFO_PTR = soundInfo;
    M4A_TIME(SoundInit, 0x2A, 0x82, M4A_AT(CpuSet, 0), 0x040000C6, 0x040000D2, 0x04000084, 0x04000082, 0x04000089,
             0x04000089, 0x040000BC, 0x040000C0, 0x040000C8, 0x040000CC, M4A_IW);
    CpuFill32(0, soundInfo, sizeof(struct SoundMixerState));
    M4A_TIME(CpuSet, 0x2, 0x2, M4A_BACK);

    soundInfo->numChans = 8;
    soundInfo->masterVol = 15;
    soundInfo->plynote = MP2K_event_nxx;
    soundInfo->CgbSound = MP2K_event_null;
    soundInfo->CgbOscOff = (CgbOscOffFunc)MP2K_event_null;
    soundInfo->MidiKeyToCgbFreq = (MidiKeyToCgbFreqFunc)MP2K_event_null;
    soundInfo->ExtVolPit = (ExtVolPitFunc)MP2K_event_null;

    M4A_TIME(SoundInit, 0x84, 0xA0, M4A_AT(MPlayJumpTableCopy, 0), M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW,
             M4A_EW);
    MPlayJumpTableCopy((void **)gMPlayJumpTable);

    soundInfo->MPlayJumpTable = gMPlayJumpTable;

    M4A_TIME(SoundInit, 0xA2, 0xAA, M4A_AT(SampleFreqSet, 0), M4A_EW);
    SampleFreqSet(SOUND_MODE_FREQ_13379);

    soundInfo->lockStatus = ID_NUMBER;
    M4A_TIME(SoundInit, 0xAC, 0xB6, M4A_BACK, M4A_EW);
}

void SampleFreqSet(u32 freq)
{
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;

    freq = (freq & 0xF0000) >> 16;
    soundInfo->freqOption = freq;

    soundInfo->samplesPerFrame = gPcmSamplesPerVBlankTable[freq - 1];
    M4A_TIME(SampleFreqSet, 0x0, 0x28, M4A_AT(__divsi3, 0), M4A_IW, M4A_EW, M4A_ROM, M4A_EW);
    M4A_DIVIDE(PCM_DMA_BUF_SIZE, soundInfo->samplesPerFrame);
    soundInfo->framesPerDmaCycle = PCM_DMA_BUF_SIZE / soundInfo->samplesPerFrame;

    // LCD refresh rate 59.7275Hz
    M4A_TIME(SampleFreqSet, 0x2A, 0x38, M4A_AT(__divsi3, 0), M4A_EW, 597275);
    M4A_DIVIDE(597275 * soundInfo->samplesPerFrame + 5000, 10000);
    soundInfo->sampleRate = (597275 * soundInfo->samplesPerFrame + 5000) / 10000;

    // CPU freq 16.78Mhz
    M4A_TIME(SampleFreqSet, 0x3A, 0x44, M4A_AT(__divsi3, 0), M4A_EW);
    M4A_DIVIDE(0x1000000, soundInfo->sampleRate);
    soundInfo->sampleRateReciprocal = (0x1000000 / soundInfo->sampleRate + 1) >> 1;

    // Turn off timer 0.
    M4A_SET(REG_TM0CNT_H, 0);

    // cycles per LCD fresh 280896
    M4A_TIME(SampleFreqSet, 0x46, 0x58, M4A_AT(__divsi3, 0), M4A_EW, 0x04000102);
    M4A_DIVIDE(280896, soundInfo->samplesPerFrame);
    M4A_SET(REG_TM0CNT_L, -(280896 / soundInfo->samplesPerFrame));

    M4A_TIME(SampleFreqSet, 0x5A, 0x60, M4A_AT(m4aSoundVSyncOn, 0), 0x04000100);
    m4aSoundVSyncOn();
    // each look at the line count is at its load's time: the runs before it come first
    M4A_TIME(SampleFreqSet, 0x62, 0x62, M4A_AT(SampleFreqSet, 0x64));
    while (*(vu8 *)REG_ADDR_VCOUNT == 159)
        M4A_TIME(SampleFreqSet, 0x64, 0x68, M4A_AT(SampleFreqSet, 0x64), 0x04000006);
    M4A_TIME(SampleFreqSet, 0x64, 0x6A, M4A_AT(SampleFreqSet, 0x6C), 0x04000006);

    while (*(vu8 *)REG_ADDR_VCOUNT != 159)
        M4A_TIME(SampleFreqSet, 0x6C, 0x70, M4A_AT(SampleFreqSet, 0x6C), 0x04000006);
    M4A_SET(REG_TM0CNT_H, TIMER_ENABLE | TIMER_1CLK);
    M4A_TIME(SampleFreqSet, 0x6C, 0x7C, M4A_BACK, 0x04000006, 0x04000102);
}

void m4aSoundMode(u32 mode)
{
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;
    u32 temp;

    if (soundInfo->lockStatus != ID_NUMBER) {
        M4A_TIME(m4aSoundMode, 0x0, 0xE, M4A_AT(m4aSoundMode, 0x86), M4A_IW, M4A_REACH(soundInfo));
        M4A_TIME(m4aSoundMode, 0x86, 0x8A, M4A_BACK);
        return;
    }

    soundInfo->lockStatus++;

    temp = mode & (SOUND_MODE_REVERB_SET | SOUND_MODE_REVERB_VAL);
    M4A_TIME(m4aSoundMode, 0x0, 0x1A, M4A_AT(m4aSoundMode, temp ? 0x1C : 0x22), M4A_IW, M4A_REACH(soundInfo),
             M4A_REACH(soundInfo));

    if (temp) {
        soundInfo->reverb = temp & SOUND_MODE_REVERB_VAL;
        M4A_TIME(m4aSoundMode, 0x1C, 0x20, M4A_AT(m4aSoundMode, 0x22), M4A_REACH(soundInfo));
    }

    temp = mode & SOUND_MODE_MAXCHN;
    M4A_TIME(m4aSoundMode, 0x22, 0x2A, M4A_AT(m4aSoundMode, temp ? 0x2C : 0x42));

    if (temp) {
        struct MixerSource *chan;

        soundInfo->numChans = temp >> SOUND_MODE_MAXCHN_SHIFT;

        temp = MAX_DIRECTSOUND_CHANNELS;
        chan = &soundInfo->chans[0];
        M4A_TIME(m4aSoundMode, 0x2C, 0x36, M4A_AT(m4aSoundMode, 0x38), M4A_REACH(soundInfo));

        while (temp != 0) {
            chan->status = 0;
            temp--;
            chan++;
            M4A_TIME(m4aSoundMode, 0x38, 0x40, M4A_AT(m4aSoundMode, temp != 0 ? 0x38 : 0x42), M4A_REACH(chan - 1));
        }
    }

    temp = mode & SOUND_MODE_MASVOL;
    M4A_TIME(m4aSoundMode, 0x42, 0x4A, M4A_AT(m4aSoundMode, temp ? 0x4C : 0x50));

    if (temp) {
        soundInfo->masterVol = temp >> SOUND_MODE_MASVOL_SHIFT;
        M4A_TIME(m4aSoundMode, 0x4C, 0x4E, M4A_AT(m4aSoundMode, 0x50), M4A_REACH(soundInfo));
    }

    temp = mode & SOUND_MODE_DA_BIT;
    M4A_TIME(m4aSoundMode, 0x50, 0x58, M4A_AT(m4aSoundMode, temp ? 0x5A : 0x6E));

    if (temp) {
        temp = (temp & 0x300000) >> 14;
        M4A_SET(REG_SOUNDBIAS_H, (REG_SOUNDBIAS_H & 0x3F) | temp);
        M4A_TIME(m4aSoundMode, 0x5A, 0x6C, M4A_AT(m4aSoundMode, 0x6E), 0x04000089, 0x04000089);
    }

    temp = mode & SOUND_MODE_FREQ;
    M4A_TIME(m4aSoundMode, 0x6E, 0x76, M4A_AT(m4aSoundMode, temp ? 0x78 : 0x82));

    if (temp) {
        M4A_TIME(m4aSoundMode, 0x78, 0x7A, M4A_AT(m4aSoundVSyncOff, 0));
        m4aSoundVSyncOff();
        M4A_TIME(m4aSoundMode, 0x7C, 0x80, M4A_AT(SampleFreqSet, 0));
        SampleFreqSet(temp);
    }

    soundInfo->lockStatus = ID_NUMBER;
    M4A_TIME(m4aSoundMode, 0x82, 0x8A, M4A_BACK, M4A_REACH(soundInfo));
}

void SoundClear(void)
{
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;
    s32 i;
    struct MixerSource *chan;

    if (soundInfo->lockStatus != ID_NUMBER)
        return;

    soundInfo->lockStatus++;

    i = MAX_DIRECTSOUND_CHANNELS;
    chan = &soundInfo->chans[0];

    while (i > 0) {
        chan->status = 0;
        i--;
        chan = (void *)((intptr_t)chan + sizeof(struct MixerSource));
    }

    chan = soundInfo->cgbChans;

    if (chan) {
        i = 1;

        while (i <= 4) {
            soundInfo->CgbOscOff(i);
            chan->status = 0;
            i++;
            chan = (void *)((intptr_t)chan + sizeof(struct MixerSource));
        }
    }

    soundInfo->lockStatus = ID_NUMBER;
}

void m4aSoundVSyncOff(void)
{
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;

    if (soundInfo->lockStatus >= ID_NUMBER && soundInfo->lockStatus <= ID_NUMBER + 1) {
        soundInfo->lockStatus += 10;

        // each channel's control is timed as it's written, before the write of its top half below
        if (REG_DMA1CNT & (DMA_REPEAT << 16)) {
            M4A_TIME(m4aSoundVSyncOff, 0x0, 0x24, M4A_AT(m4aSoundVSyncOff, 0x26), M4A_IW, M4A_EW, M4A_EW, 0x040000C4);
            M4A_SET(REG_DMA1CNT, ((DMA_ENABLE | DMA_START_NOW | DMA_32BIT | DMA_SRC_INC | DMA_DEST_FIXED) << 16) | 4);
            M4A_TIME(m4aSoundVSyncOff, 0x26, 0x28, M4A_AT(m4aSoundVSyncOff, 0x2A), 0x040000C4);
        } else
            M4A_TIME(m4aSoundVSyncOff, 0x0, 0x24, M4A_AT(m4aSoundVSyncOff, 0x2A), M4A_IW, M4A_EW, M4A_EW, 0x040000C4);

        if (REG_DMA2CNT & (DMA_REPEAT << 16)) {
            M4A_TIME(m4aSoundVSyncOff, 0x2A, 0x32, M4A_AT(m4aSoundVSyncOff, 0x34), 0x040000D0);
            M4A_SET(REG_DMA2CNT, ((DMA_ENABLE | DMA_START_NOW | DMA_32BIT | DMA_SRC_INC | DMA_DEST_FIXED) << 16) | 4);
            M4A_TIME(m4aSoundVSyncOff, 0x34, 0x36, M4A_AT(m4aSoundVSyncOff, 0x38), 0x040000D0);
        } else
            M4A_TIME(m4aSoundVSyncOff, 0x2A, 0x32, M4A_AT(m4aSoundVSyncOff, 0x38), 0x040000D0);

        M4A_SET(REG_DMA1CNT_H, DMA_32BIT);
        M4A_SET(REG_DMA2CNT_H, DMA_32BIT);

        M4A_TIME(m4aSoundVSyncOff, 0x38, 0x56, M4A_AT(CpuSet, 0), 0x040000C6, 0x040000D2);
        CpuFill32(0, soundInfo->pcmBuffer, sizeof(soundInfo->pcmBuffer));
        M4A_TIME(CpuSet, 0x2, 0x2, M4A_BACK);
    } else  // already off, as when a save is written again before the sound is back
        M4A_TIME(m4aSoundVSyncOff, 0x0, 0x10, M4A_AT(m4aSoundVSyncOff, 0x58), M4A_IW, M4A_EW);
    M4A_TIME(m4aSoundVSyncOff, 0x58, 0x5C, M4A_BACK);
}

void m4aSoundVSyncOn(void)
{
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;
    u32 lockStatus = soundInfo->lockStatus;

    if (lockStatus == ID_NUMBER)
        return;

    M4A_SET(REG_DMA1CNT_H, DMA_ENABLE | DMA_START_SPECIAL | DMA_32BIT | DMA_REPEAT);
    M4A_SET(REG_DMA2CNT_H, DMA_ENABLE | DMA_START_SPECIAL | DMA_32BIT | DMA_REPEAT);

    soundInfo->dmaCounter = 0;
    soundInfo->lockStatus = lockStatus - 10;
    M4A_TIME(m4aSoundVSyncOn, 0x0, 0x2C, M4A_BACK, M4A_IW, M4A_EW, 0x040000C6, 0x040000D2, M4A_EW, M4A_EW, M4A_EW);
}

void MPlayOpen(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *tracks, u8 trackCount)
{
    struct SoundMixerState *soundInfo;

    if (trackCount == 0)
        return;

    if (trackCount > MAX_MUSICPLAYER_TRACKS) {
        trackCount = MAX_MUSICPLAYER_TRACKS;
        M4A_TIME(MPlayOpen, 0x0, 0x12, M4A_AT(MPlayOpen, 0x14));
    } else
        M4A_TIME(MPlayOpen, 0x0, 0x10, M4A_AT(MPlayOpen, 0x14));

    soundInfo = SOUND_INFO_PTR;

    if (soundInfo->lockStatus != ID_NUMBER)
        return;

    soundInfo->lockStatus++;

    M4A_TIME(MPlayOpen, 0x14, 0x28, M4A_AT(Clear64byte, 0), M4A_IW, M4A_EW, M4A_EW);
    Clear64byte(mplayInfo);

    mplayInfo->tracks = tracks;
    mplayInfo->trackCount = trackCount;
    mplayInfo->status = MUSICPLAYER_STATUS_PAUSE;
    M4A_TIME(MPlayOpen, 0x2A, 0x38, M4A_AT(MPlayOpen, 0x3A), M4A_EW, M4A_EW, M4A_EW);

    while (trackCount != 0) {
        tracks->status = 0;
        trackCount--;
        tracks++;
        // each turn but the last, which goes on below
#ifdef M4A_TIMED
        if (trackCount != 0)
            M4A_TIME(MPlayOpen, 0x3A, 0x46, M4A_AT(MPlayOpen, 0x3A), M4A_EW);
#endif
    }

    // append music player and MP2KPlayerMain to linked list

    if (soundInfo->MPlayMainHead != NULL) {
        mplayInfo->nextPlayerFunc = soundInfo->MPlayMainHead;
        mplayInfo->nextPlayer = soundInfo->musicPlayerHead;
        // NULL assignment semantically useless, but required for match
        soundInfo->MPlayMainHead = NULL;
    }

    soundInfo->musicPlayerHead = mplayInfo;
    soundInfo->MPlayMainHead = MP2KPlayerMain;

    soundInfo->lockStatus = ID_NUMBER;
    mplayInfo->lockStatus = ID_NUMBER;
#ifdef M4A_TIMED
    // the chain had a player before, which this one now leads to, or none
    if (mplayInfo->nextPlayerFunc != NULL)
        M4A_TIME(MPlayOpen, 0x3A, 0x68, M4A_BACK, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW, M4A_EW,
                 M4A_EW);
    else {
        M4A_TIME(MPlayOpen, 0x3A, 0x4C, M4A_AT(MPlayOpen, 0x58), M4A_EW, M4A_EW);
        M4A_TIME(MPlayOpen, 0x58, 0x68, M4A_BACK, M4A_EW, M4A_EW, M4A_EW, M4A_EW);
    }
#endif
}

#if defined(M4A_TIMED) && defined(ADDRESS_MPlayStart)
#define START_TIMED
#define START_TIME(from, to, next, ...) M4A_TIME(MPlayStart, from, to, next, ##__VA_ARGS__)
#define START_TIME_WHEN(condition, from, to, next, ...) \
    M4A_TIME_WHEN(condition, MPlayStart, from, to, next, ##__VA_ARGS__)
#else
#define START_TIME(from, to, next, ...)
#define START_TIME_WHEN(condition, from, to, next, ...)
#endif

void MPlayStart(struct MP2KPlayerState *mplayInfo, struct MP2KSongHeader *songHeader)
{
    s32 i;
    u8 checkSongPriority;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER) {
        START_TIME(0x0, 0x10, M4A_AT(MPlayStart, 0xD6), M4A_REACH(mplayInfo));
        START_TIME(0xD6, 0xDE, M4A_BACK);
        return;
    }
    START_TIME(0x0, 0x10, M4A_AT(MPlayStart, 0x12), M4A_REACH(mplayInfo));

    checkSongPriority = mplayInfo->checkSongPriority;

#ifdef START_TIMED
    {
        // the original's tests in its own order, each a run to the next: whether the player checks priorities, then
        // whether its song is over, by its first track or by its status, and last the two priorities
        int starts = !checkSongPriority, priorities = 0;
        START_TIME(0x12, 0x18, M4A_AT(MPlayStart, starts ? 0x42 : 0x1A), M4A_REACH(mplayInfo), M4A_ROM);
        if (!starts && !mplayInfo->songHeader) {
            START_TIME(0x1A, 0x1E, M4A_AT(MPlayStart, 0x2C), M4A_REACH(mplayInfo));
        } else if (!starts) {
            priorities = (mplayInfo->tracks[0].status & MPT_FLG_START) != 0;
            START_TIME(0x1A, 0x2A, M4A_AT(MPlayStart, priorities ? 0x38 : 0x2C), M4A_REACH(mplayInfo),
                       M4A_REACH(mplayInfo), M4A_REACH(&mplayInfo->tracks[0]));
        }
        if (!starts && !priorities) {
            u32 status = mplayInfo->status;
            if ((status & MUSICPLAYER_STATUS_TRACK) == 0) {
                START_TIME(0x2C, 0x32, M4A_AT(MPlayStart, 0x42), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
                starts = 1;
            } else {
                starts = (status & MUSICPLAYER_STATUS_PAUSE) != 0;
                priorities = !starts;
                START_TIME(0x2C, 0x36, M4A_AT(MPlayStart, starts ? 0x42 : 0x38), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
            }
        }
        if (priorities) {
            starts = mplayInfo->priority <= songHeader->priority;
            START_TIME(0x38, 0x40, M4A_AT(MPlayStart, starts ? 0x42 : 0xD6), M4A_ROM, M4A_REACH(mplayInfo));
        }
        if (!starts) START_TIME(0xD6, 0xDE, M4A_BACK);
    }
#endif

    if (!checkSongPriority
        || ((!mplayInfo->songHeader || !(mplayInfo->tracks[0].status & MPT_FLG_START))
            && ((mplayInfo->status & MUSICPLAYER_STATUS_TRACK) == 0 || (mplayInfo->status & MUSICPLAYER_STATUS_PAUSE)))
        || (mplayInfo->priority <= songHeader->priority)) {
        // the player's settings, a store each: a frame's end can come between any two, as one does in a load, and the
        // Dreamport's frame ends after the run it comes in, so each store starts its own run and the frame ends with
        // only the stores the console made
        START_TIME(0x42, 0x44, M4A_AT(MPlayStart, 0x46), M4A_REACH(mplayInfo));
        mplayInfo->lockStatus++;
        START_TIME(0x46, 0x48, M4A_AT(MPlayStart, 0x4A), M4A_REACH(mplayInfo));
        mplayInfo->status = 0;
        START_TIME(0x4A, 0x4A, M4A_AT(MPlayStart, 0x4C), M4A_REACH(mplayInfo));
        mplayInfo->songHeader = songHeader;
        START_TIME(0x4C, 0x4E, M4A_AT(MPlayStart, 0x50), M4A_REACH(mplayInfo), M4A_ROM);
        mplayInfo->voicegroup = songHeader->voicegroup;
        START_TIME(0x50, 0x50, M4A_AT(MPlayStart, 0x52), M4A_REACH(mplayInfo));
        mplayInfo->priority = songHeader->priority;
        START_TIME(0x52, 0x52, M4A_AT(MPlayStart, 0x54), M4A_REACH(mplayInfo));
        mplayInfo->clock = 0;
        START_TIME(0x54, 0x56, M4A_AT(MPlayStart, 0x58), M4A_REACH(mplayInfo));
        mplayInfo->tempoRawBPM = 150;
        START_TIME(0x58, 0x58, M4A_AT(MPlayStart, 0x5A), M4A_REACH(mplayInfo));
        mplayInfo->tempoInterval = 150;
        START_TIME(0x5A, 0x5C, M4A_AT(MPlayStart, 0x5E), M4A_REACH(mplayInfo));
        mplayInfo->tempoScale = 0x100;
        START_TIME(0x5E, 0x5E, M4A_AT(MPlayStart, 0x60), M4A_REACH(mplayInfo));
        mplayInfo->tempoCounter = 0;
        START_TIME(0x60, 0x60, M4A_AT(MPlayStart, 0x62), M4A_REACH(mplayInfo));
        mplayInfo->fadeInterval = 0;

        i = 0;
        track = mplayInfo->tracks;
        // then its tracks: each of the song's has its start, each one more of the player's is stopped, and the count
        // each loop tests first is the song's, then the player's
        START_TIME(0x62, 0x6C, M4A_AT(MPlayStart, 0 < songHeader->trackCount ? 0x6E : 0xA2), M4A_REACH(mplayInfo),
                   M4A_REACH(mplayInfo), M4A_ROM);
        START_TIME_WHEN(0 < songHeader->trackCount, 0x6E, 0x72,
                        M4A_AT(MPlayStart, 0 < mplayInfo->trackCount ? 0x74 : 0xC2), M4A_REACH(mplayInfo));

        while (i < songHeader->trackCount && i < mplayInfo->trackCount) {
            START_TIME(i == 0 ? 0x74 : 0x76, 0x7C, M4A_AT(TrackStop, 0));
            // `i` and `track` are each set with `=`, so the console's stack has them at this call, as in MPlayStop
            TrackStop(mplayInfo, track);
            track->status = MPT_FLG_EXIST | MPT_FLG_START;
            track->chan = 0;
            track->cmdPtr = songHeader->part[i];
            START_TIME(0x7E, 0x9A, M4A_AT(MPlayStart, i + 1 < songHeader->trackCount ? 0x9C : 0xA2), M4A_REACH(track),
                       M4A_REACH(track), M4A_ROM, M4A_REACH(track), M4A_ROM);
            START_TIME_WHEN(i + 1 < songHeader->trackCount, 0x9C, 0xA0,
                            M4A_AT(MPlayStart, i + 1 < mplayInfo->trackCount ? 0x76 : 0xA2), M4A_REACH(mplayInfo));
            i = i + 1;
            track = track + 1;
        }

#ifdef START_TIMED
        // the player's count tested again, but where the first loop's first test of it ended both
        s32 stopsFrom = i;
        START_TIME_WHEN(!(i == 0 && 0 < songHeader->trackCount && mplayInfo->trackCount == 0), 0xA2, 0xA6,
                        M4A_AT(MPlayStart, i < mplayInfo->trackCount ? 0xA8 : 0xC2), M4A_REACH(mplayInfo));
#endif
        while (i < mplayInfo->trackCount) {
            START_TIME(i == stopsFrom ? 0xA8 : 0xAC, 0xB2, M4A_AT(TrackStop, 0));
            TrackStop(mplayInfo, track);
            track->status = 0;
            START_TIME(0xB4, 0xC0, M4A_AT(MPlayStart, i + 1 < mplayInfo->trackCount ? 0xAC : 0xC2), M4A_REACH(track),
                       M4A_REACH(mplayInfo));
            i = i + 1;
            track = track + 1;
        }

        START_TIME(0xC2, 0xCA, M4A_AT(MPlayStart, (songHeader->reverb & SOUND_MODE_REVERB_SET) ? 0xCC : 0xD2), M4A_ROM);
        if (songHeader->reverb & SOUND_MODE_REVERB_SET) {
            START_TIME(0xCC, 0xD0, M4A_AT(m4aSoundMode, 0), M4A_ROM);
            // r4 still has the track after the last one, which m4aSoundMode saves
            M4A_SAVED(-12, gba_stack_address(M4A_REACH(track)));
            m4aSoundMode(songHeader->reverb);
        }

        mplayInfo->lockStatus = ID_NUMBER;
        START_TIME(0xD2, 0xDE, M4A_BACK, M4A_REACH(mplayInfo));
    }
}

void MPlayStop(struct MP2KPlayerState *mplayInfo)
{
    s32 i;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER) {
        M4A_TIME(MPlayStop, 0x0, 0xA, M4A_AT(MPlayStop, 0x36), M4A_REACH(mplayInfo));
        M4A_TIME(MPlayStop, 0x36, 0x3A, M4A_BACK);
        return;
    }

    mplayInfo->lockStatus++;
    mplayInfo->status |= MUSICPLAYER_STATUS_PAUSE;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    M4A_TIME(MPlayStop, 0x0, 0x20, M4A_AT(MPlayStop, i > 0 ? 0x22 : 0x32), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo),
             M4A_REACH(mplayInfo), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));

    while (i > 0) {
        M4A_TIME(MPlayStop, 0x22, 0x28, M4A_AT(TrackStop, 0));
        TrackStop(mplayInfo, track);
        // each set with `=`, so the console's stack has them at TrackStop's call (tools/README.md, The console's stack)
        i = i - 1;
        track = track + 1;
        M4A_TIME(MPlayStop, 0x2A, 0x30, M4A_AT(MPlayStop, i > 0 ? 0x22 : 0x32));
    }

    mplayInfo->lockStatus = ID_NUMBER;
    M4A_TIME(MPlayStop, 0x32, 0x3A, M4A_BACK, M4A_REACH(mplayInfo));
}

void FadeOutBody(struct MP2KPlayerState *mplayInfo)
{
    s32 i;
    struct MP2KTrack *track;
    u16 fadeOV;

    if (mplayInfo->fadeInterval == 0) {
        M4A_PLAY_TIME(FadeOutBody, 0x0, 0x8, M4A_AT(FadeOutBody, 0xC2), M4A_REACH(mplayInfo));
        M4A_PLAY_TIME(FadeOutBody, 0xC2, 0xC6, M4A_BACK);
        return;
    }
    M4A_PLAY_TIME(FadeOutBody, 0x0, 0x8, M4A_AT(FadeOutBody, 0xA), M4A_REACH(mplayInfo));
    if (--mplayInfo->fadeCounter != 0) {
        M4A_PLAY_TIME(FadeOutBody, 0xA, 0x1A, M4A_AT(FadeOutBody, 0xC2),
                      M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
        M4A_PLAY_TIME(FadeOutBody, 0xC2, 0xC6, M4A_BACK);
        return;
    }
    M4A_PLAY_TIME(FadeOutBody, 0xA, 0x1A, M4A_AT(FadeOutBody, 0x1C),
                  M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));

    mplayInfo->fadeCounter = mplayInfo->fadeInterval;

    if (mplayInfo->fadeOV & FADE_IN) {
        M4A_PLAY_TIME(FadeOutBody, 0x1C, 0x26, M4A_AT(FadeOutBody, 0x28),
                      M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
        if ((u16)(mplayInfo->fadeOV += (4 << FADE_VOL_SHIFT)) >= (64 << FADE_VOL_SHIFT)) {
            M4A_PLAY_TIME(FadeOutBody, 0x28, 0x3C, M4A_AT(FadeOutBody, 0x96),
                          M4A_REACH(mplayInfo), M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
            mplayInfo->fadeOV = (64 << FADE_VOL_SHIFT);
            mplayInfo->fadeInterval = 0;
        } else {
            M4A_PLAY_TIME(FadeOutBody, 0x28, 0x32, M4A_AT(FadeOutBody, 0x96),
                          M4A_REACH(mplayInfo));
        }
    } else {
        M4A_PLAY_TIME(FadeOutBody, 0x1C, 0x26, M4A_AT(FadeOutBody, 0x44),
                      M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
        if ((s16)(mplayInfo->fadeOV -= (4 << FADE_VOL_SHIFT)) <= 0) {
            M4A_PLAY_TIME(FadeOutBody, 0x44, 0x50, M4A_AT(FadeOutBody, 0x52), M4A_REACH(mplayInfo));
            i = mplayInfo->trackCount;
            track = mplayInfo->tracks;
            M4A_PLAY_TIME(FadeOutBody, 0x52, 0x58, M4A_AT(FadeOutBody, i > 0 ? 0x5A : 0x76),
                          M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));

            while (i > 0) {
                u32 val;

                M4A_PLAY_TIME(FadeOutBody, 0x5A, 0x60, M4A_AT(TrackStop, 0));
                TrackStop(mplayInfo, track);

                val = TEMPORARY_FADE;
                fadeOV = mplayInfo->fadeOV;
                val &= fadeOV;

                if (!val) {
                    M4A_PLAY_TIME(FadeOutBody, 0x62, 0x6C, M4A_AT(FadeOutBody, 0x6E),
                                  M4A_REACH(mplayInfo), M4A_REACH(track));
                    track->status = 0;
                } else {
                    M4A_PLAY_TIME(FadeOutBody, 0x62, 0x6A, M4A_AT(FadeOutBody, 0x6E),
                                  M4A_REACH(mplayInfo));
                }

                i--;
                track++;
                M4A_PLAY_TIME(FadeOutBody, 0x6E, 0x74, M4A_AT(FadeOutBody, i > 0 ? 0x5A : 0x76));
            }

            if (mplayInfo->fadeOV & TEMPORARY_FADE) {
                M4A_PLAY_TIME(FadeOutBody, 0x76, 0x88, M4A_AT(FadeOutBody, 0x8E),
                              M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
                mplayInfo->status |= MUSICPLAYER_STATUS_PAUSE;
            } else {
                M4A_PLAY_TIME(FadeOutBody, 0x76, 0x7E, M4A_AT(FadeOutBody, 0x8A),
                              M4A_REACH(mplayInfo));
                M4A_PLAY_TIME(FadeOutBody, 0x8A, 0x8C, M4A_AT(FadeOutBody, 0x8E));
                mplayInfo->status = MUSICPLAYER_STATUS_PAUSE;
            }

            mplayInfo->fadeInterval = 0;
            M4A_PLAY_TIME(FadeOutBody, 0x8E, 0x94, M4A_AT(FadeOutBody, 0xC2),
                          M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
            M4A_PLAY_TIME(FadeOutBody, 0xC2, 0xC6, M4A_BACK);
            return;
        }
        M4A_PLAY_TIME(FadeOutBody, 0x44, 0x50, M4A_AT(FadeOutBody, 0x96), M4A_REACH(mplayInfo));
    }

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    M4A_PLAY_TIME(FadeOutBody, 0x96, 0x9C, M4A_AT(FadeOutBody, i > 0 ? 0x9E : 0xC2),
                  M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));
    if (i > 0)
        M4A_PLAY_TIME(FadeOutBody, 0x9E, 0xA2, M4A_AT(FadeOutBody, 0xA4));

    while (i > 0) {
        if (track->status & MPT_FLG_EXIST) {
            fadeOV = mplayInfo->fadeOV;

            track->volPublic = (fadeOV >> FADE_VOL_SHIFT);
            track->status |= MPT_FLG_VOLCHG;
            M4A_PLAY_TIME(FadeOutBody, 0xA4, 0xB8, M4A_AT(FadeOutBody, 0xBA),
                          M4A_REACH(track), M4A_REACH(mplayInfo), M4A_REACH(track), M4A_REACH(track));
        } else {
            M4A_PLAY_TIME(FadeOutBody, 0xA4, 0xAC, M4A_AT(FadeOutBody, 0xBA), M4A_REACH(track));
        }

        i--;
        track++;
        M4A_PLAY_TIME(FadeOutBody, 0xBA, 0xC0, M4A_AT(FadeOutBody, i > 0 ? 0xA4 : 0xC2));
    }
    M4A_PLAY_TIME(FadeOutBody, 0xC2, 0xC6, M4A_BACK);
}

void TrkVolPitSet(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    if (track->status & MPT_FLG_VOLSET) {
        s32 x;
        s32 y;
#ifdef MATCHING
        x = (u32)(track->vol * track->volPublic) >> 5;

        if (track->modType == 1)
            x = (u32)(x * (track->modCalculated + 128)) >> 7;
#else
        u32 vp = track->volPublic;

        x = (u32)(track->vol * vp) >> 5;
        M4A_PLAY_TIME(TrkVolPitSet, 0x0, 0xC, M4A_AT(TrkVolPitSet, 0xE), M4A_REACH(track));
        M4A_PLAY_TIME(TrkVolPitSet, 0xE, 0x1C, M4A_AT(TrkVolPitSet, track->modType == 1 ? 0x1E : 0x28),
                      M4A_REACH(track), M4A_REACH(track), vp, M4A_REACH(track));

        if (track->modType == 1) {
            u32 m = (u32)(track->modCalculated + 128);
            x = (u32)(x * m) >> 7;
            M4A_PLAY_TIME(TrkVolPitSet, 0x1E, 0x26, M4A_AT(TrkVolPitSet, 0x28),
                          M4A_REACH(track), m);
        }
#endif

        y = 2 * track->pan + track->panPublic;
        M4A_PLAY_TIME(TrkVolPitSet, 0x28, 0x36, M4A_AT(TrkVolPitSet, track->modType == 2 ? 0x38 : 0x3E),
                      M4A_REACH(track), M4A_REACH(track));

        if (track->modType == 2) {
            y += track->modCalculated;
            M4A_PLAY_TIME(TrkVolPitSet, 0x38, 0x3C, M4A_AT(TrkVolPitSet, 0x3E), M4A_REACH(track));
        }

        if (y < -128) {
            M4A_PLAY_TIME(TrkVolPitSet, 0x3E, 0x48, M4A_AT(TrkVolPitSet, 0x50));
            y = -128;
        } else if (y > 127) {
            M4A_PLAY_TIME(TrkVolPitSet, 0x3E, 0x44, M4A_AT(TrkVolPitSet, 0x4A));
            M4A_PLAY_TIME(TrkVolPitSet, 0x4A, 0x4E, M4A_AT(TrkVolPitSet, 0x50));
            y = 127;
        } else {
            M4A_PLAY_TIME(TrkVolPitSet, 0x3E, 0x44, M4A_AT(TrkVolPitSet, 0x4A));
            M4A_PLAY_TIME(TrkVolPitSet, 0x4A, 0x4C, M4A_AT(TrkVolPitSet, 0x50));
        }

        track->volRightCalculated = (u32)((y + 128) * x) >> 8;
        track->volLeftCalculated = (u32)((127 - y) * x) >> 8;
        M4A_PLAY_TIME(TrkVolPitSet, 0x50, 0x62, M4A_AT(TrkVolPitSet, 0x64),
                      (u32)(y + 128), M4A_REACH(track), (u32)(127 - y), M4A_REACH(track));
    } else {
        M4A_PLAY_TIME(TrkVolPitSet, 0x0, 0xC, M4A_AT(TrkVolPitSet, 0x64), M4A_REACH(track));
    }

    if (track->status & MPT_FLG_PITSET) {
        s32 bend = track->bend * track->bendRange;
        s32 x = (track->tune + bend) * 4 + (track->keyShift << 8) + (track->keyShiftPublic << 8) + track->pitchPublic;

        M4A_PLAY_TIME(TrkVolPitSet, 0x64, 0x6E, M4A_AT(TrkVolPitSet, 0x70), M4A_REACH(track));
        M4A_PLAY_TIME(TrkVolPitSet, 0x70, 0x98, M4A_AT(TrkVolPitSet, track->modType == 0 ? 0x9A : 0xA2),
                      M4A_REACH(track), M4A_REACH(track), (u32)(s32)track->bend,
                      M4A_REACH(track), M4A_REACH(track), M4A_REACH(track), M4A_REACH(track), M4A_REACH(track));
        if (track->modType == 0) {
            x += 16 * track->modCalculated;
            M4A_PLAY_TIME(TrkVolPitSet, 0x9A, 0xA0, M4A_AT(TrkVolPitSet, 0xA2), M4A_REACH(track));
        }

        track->keyShiftCalculated = x >> 8;
        track->pitchCalculated = x;
        M4A_PLAY_TIME(TrkVolPitSet, 0xA2, 0xA6, M4A_AT(TrkVolPitSet, 0xA8),
                      M4A_REACH(track), M4A_REACH(track));
    } else {
        M4A_PLAY_TIME(TrkVolPitSet, 0x64, 0x6E, M4A_AT(TrkVolPitSet, 0xA8), M4A_REACH(track));
    }

    track->status &= ~(MPT_FLG_PITSET | MPT_FLG_VOLSET);
    M4A_PLAY_TIME(TrkVolPitSet, 0xA8, 0xB2, M4A_BACK, M4A_REACH(track));
}

u32 MidiKeyToCgbFreq(u8 chanNum, u8 key, u8 fineAdjust)
{
    if (chanNum == 4) {
        u32 k = key;
        if (key <= 20) {
            M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x0, 0x1A, M4A_AT(MidiKeyToCgbFreq, 0x2A));
            key = 0;
        } else {
            key -= 21;
            if (key > 59) {
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x0, 0x16, M4A_AT(MidiKeyToCgbFreq, 0x1C));
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x1C, 0x28, M4A_AT(MidiKeyToCgbFreq, 0x2A));
                key = 59;
            } else {
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x0, 0x16, M4A_AT(MidiKeyToCgbFreq, 0x1C));
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x1C, 0x26, M4A_AT(MidiKeyToCgbFreq, 0x2A));
            }
        }
        k = key;
        M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x2A, 0x30, M4A_AT(MidiKeyToCgbFreq, 0x9A), M4A_REACH(&gNoiseTable[k]));
        M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x9A, 0x9E, M4A_BACK);

        return gNoiseTable[key];
    } else {
        s32 val1;
        s32 val2;
        u32 fa = fineAdjust;
        u32 k;

        if (key <= 35) {
            M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x0, 0x12, M4A_AT(MidiKeyToCgbFreq, 0x38));
            M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x38, 0x42, M4A_AT(MidiKeyToCgbFreq, 0x56));
            fineAdjust = 0;
            fa = 0;
            key = 0;
        } else {
            key -= 36;
            M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x0, 0x12, M4A_AT(MidiKeyToCgbFreq, 0x38));
            M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x38, 0x3A, M4A_AT(MidiKeyToCgbFreq, 0x44));
            if (key > 130) {
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x44, 0x54, M4A_AT(MidiKeyToCgbFreq, 0x56));
                key = 130;
                fineAdjust = 255;
                fa = 255;
            } else {
                M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x44, 0x4E, M4A_AT(MidiKeyToCgbFreq, 0x56));
            }
        }
        k = key;

        val1 = gCgbScaleTable[key];
        val1 = gCgbFreqTable[val1 & 0xF] >> (val1 >> 4);

        val2 = gCgbScaleTable[key + 1];
        val2 = gCgbFreqTable[val2 & 0xF] >> (val2 >> 4);

        M4A_PLAY_TIME(MidiKeyToCgbFreq, 0x56, 0x9E, M4A_BACK,
                      M4A_REACH(&gCgbScaleTable[k]), M4A_REACH(&gCgbFreqTable[gCgbScaleTable[k] & 0xF]),
                      M4A_REACH(&gCgbScaleTable[k + 1]), M4A_REACH(&gCgbFreqTable[gCgbScaleTable[k + 1] & 0xF]),
                      fa);

        return val1 + ((fineAdjust * (val2 - val1)) >> 8) + 2048;
    }
}

void CgbOscOff(u8 chanNum)
{
    switch (chanNum) {
        case 1:
            M4A_PLAY_TIME(CgbOscOff, 0x0, 0xE, M4A_AT(CgbOscOff, 0x10));
            M4A_PLAY_TIME(CgbOscOff, 0x10, 0x10, M4A_AT(CgbOscOff, 0x1A));
            M4A_PLAY_TIME(CgbOscOff, 0x1A, 0x1C, M4A_AT(CgbOscOff, 0x1E));
            M4A_SET(REG_NR12, 8);
            M4A_PLAY_TIME(CgbOscOff, 0x1E, 0x22, M4A_AT(CgbOscOff, 0x44), 0x04000063u);
            M4A_PLAY_TIME(CgbOscOff, 0x44, 0x44, M4A_AT(CgbOscOff, 0x46));
            M4A_SET(REG_NR14, 0x80);
            M4A_PLAY_TIME(CgbOscOff, 0x46, 0x48, M4A_BACK, 0x04000065u);
            break;
        case 2:
            M4A_PLAY_TIME(CgbOscOff, 0x0, 0x8, M4A_AT(CgbOscOff, 0x28));
            M4A_PLAY_TIME(CgbOscOff, 0x28, 0x2A, M4A_AT(CgbOscOff, 0x3E));
            M4A_PLAY_TIME(CgbOscOff, 0x3E, 0x3E, M4A_AT(CgbOscOff, 0x40));
            M4A_SET(REG_NR22, 8);
            M4A_PLAY_TIME(CgbOscOff, 0x40, 0x44, M4A_AT(CgbOscOff, 0x46), 0x04000069u);
            M4A_SET(REG_NR24, 0x80);
            M4A_PLAY_TIME(CgbOscOff, 0x46, 0x48, M4A_BACK, 0x0400006Du);
            break;
        case 3:
            M4A_PLAY_TIME(CgbOscOff, 0x0, 0xC, M4A_AT(CgbOscOff, 0x14));
            M4A_PLAY_TIME(CgbOscOff, 0x14, 0x16, M4A_AT(CgbOscOff, 0x30));
            M4A_PLAY_TIME(CgbOscOff, 0x30, 0x34, M4A_AT(CgbOscOff, 0x46));
            M4A_SET(REG_NR30, 0);
            M4A_PLAY_TIME(CgbOscOff, 0x46, 0x48, M4A_BACK, 0x04000070u);
            break;
        default:
            if (chanNum > 2) {
                M4A_PLAY_TIME(CgbOscOff, 0x0, 0xC, M4A_AT(CgbOscOff, 0x14));
                M4A_PLAY_TIME(CgbOscOff, 0x14, 0x18, M4A_AT(CgbOscOff, 0x3C));
            } else {
                M4A_PLAY_TIME(CgbOscOff, 0x0, 0x12, M4A_AT(CgbOscOff, 0x3C));
            }
            M4A_PLAY_TIME(CgbOscOff, 0x3C, 0x3E, M4A_AT(CgbOscOff, 0x40));
            M4A_SET(REG_NR42, 8);
            M4A_PLAY_TIME(CgbOscOff, 0x40, 0x44, M4A_AT(CgbOscOff, 0x46), 0x04000079u);
            M4A_SET(REG_NR44, 0x80);
            M4A_PLAY_TIME(CgbOscOff, 0x46, 0x48, M4A_BACK, 0x0400007Du);
    }
}

void CgbModVol(struct MixerSource *chan)
{
    // the decompilation's CgbPan, which the engine has inline: whether the pan is all to one side, set there if it is
    u32 rightVol = chan->rightVol;
    u32 leftVol = chan->leftVol;

    if ((rightVol = (u8)rightVol) >= (leftVol = (u8)leftVol)) {
        if (rightVol / 2 >= leftVol) {
            chan->data.cgb.pan = 0x0F;
            M4A_PLAY_TIME(CgbModVol, 0x0, 0x1E, M4A_AT(CgbModVol, 0x3A),
                          M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan));
            goto panned;
        }
        M4A_PLAY_TIME(CgbModVol, 0x0, 0x18, M4A_AT(CgbModVol, 0x2C),
                      M4A_REACH(chan), M4A_REACH(chan));
    } else {
        M4A_PLAY_TIME(CgbModVol, 0x0, 0x12, M4A_AT(CgbModVol, 0x20),
                      M4A_REACH(chan), M4A_REACH(chan));
        if (leftVol / 2 >= rightVol) {
            chan->data.cgb.pan = 0xF0;
            M4A_PLAY_TIME(CgbModVol, 0x20, 0x2A, M4A_AT(CgbModVol, 0x3A), M4A_REACH(chan));
            goto panned;
        }
        M4A_PLAY_TIME(CgbModVol, 0x20, 0x24, M4A_AT(CgbModVol, 0x2C));
    }

    chan->data.cgb.pan = 0xFF;
    chan->data.cgb.envelopeGoal = (u32)(chan->rightVol + chan->leftVol) / 16;
    M4A_PLAY_TIME(CgbModVol, 0x2C, 0x38, M4A_AT(CgbModVol, 0x4A),
                  M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan));
    M4A_PLAY_TIME(CgbModVol, 0x4A, 0x4A, M4A_AT(CgbModVol, 0x4C), M4A_REACH(chan));
    goto goal;

panned:
    chan->data.cgb.envelopeGoal = (u32)(chan->rightVol + chan->leftVol) / 16;

    if (chan->data.cgb.envelopeGoal > 15) {
        chan->data.cgb.envelopeGoal = 15;
        M4A_PLAY_TIME(CgbModVol, 0x3A, 0x4A, M4A_AT(CgbModVol, 0x4C),
                      M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan));
    } else {
        M4A_PLAY_TIME(CgbModVol, 0x3A, 0x46, M4A_AT(CgbModVol, 0x4C),
                      M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan));
    }

goal:
#ifdef MATCHING
    chan->data.cgb.sustainGoal = (chan->data.cgb.envelopeGoal * chan->data.cgb.sustain + 15) >> 4;
    chan->data.cgb.pan &= chan->data.cgb.panMask;
#else
    {
        u32 sustain = chan->data.cgb.sustain;
        chan->data.cgb.sustainGoal = (chan->data.cgb.envelopeGoal * sustain + 15) >> 4;
        chan->data.cgb.pan &= chan->data.cgb.panMask;
        M4A_PLAY_TIME(CgbModVol, 0x4C, 0x66, M4A_BACK,
                      M4A_REACH(chan), M4A_REACH(chan), sustain, M4A_REACH(chan),
                      M4A_REACH(chan), M4A_REACH(chan), M4A_REACH(chan));
    }
#endif
}

void CgbSound(void)
{
    s32 ch;
    struct MixerSource *channels;
    s32 prevC15;
    struct SoundMixerState *soundInfo = SOUND_INFO_PTR;
    vu8 *nrx0ptr;
    vu8 *nrx1ptr;
    vu8 *nrx2ptr;
    vu8 *nrx3ptr;
    vu8 *nrx4ptr;
    s32 envelopeStepTimeAndDir;

    // Most comparision operations that cast to s8 perform 'and' by 0xFF.
    int mask = 0xff;

    // the runs name the engine's state by SOUND_INFO_PTR, the same as soundInfo, which the console's stack then keeps
    // where the original keeps it, as the stack tool moves no local a macro names
    if (soundInfo->cgbCounter15) {
        soundInfo->cgbCounter15--;
        M4A_TIME(CgbSound, 0x0, 0x1E, M4A_AT(CgbSound, 0x2A), M4A_REACH(&SOUND_INFO_PTR), M4A_REACH(SOUND_INFO_PTR), M4A_REACH(SOUND_INFO_PTR));
    } else {
        soundInfo->cgbCounter15 = 14;
        M4A_TIME(CgbSound, 0x0, 0x16, M4A_AT(CgbSound, 0x24), M4A_REACH(&SOUND_INFO_PTR), M4A_REACH(SOUND_INFO_PTR));
        M4A_TIME(CgbSound, 0x24, 0x28, M4A_AT(CgbSound, 0x2A), M4A_REACH(SOUND_INFO_PTR));
    }
    M4A_TIME(CgbSound, 0x2A, 0x2E, M4A_AT(CgbSound, 0x30), M4A_REACH(SOUND_INFO_PTR));

    // only a channel that's off is timed, and the step on to the next
    for (ch = 1, channels = soundInfo->cgbChans; ch <= 4; ch++, channels++) {
        M4A_TIME_WHEN(ch > 1, CgbSound, 0x430, 0x438, M4A_AT(CgbSound, 0x30));
        if (!(channels->status & SOUND_CHANNEL_SF_ON)) {
            M4A_TIME(CgbSound, 0x30, 0x44, M4A_AT(CgbSound, 0x430), M4A_REACH(channels));
            continue;
        }

        /* 1. determine hardware channel registers */
        switch (ch) {
            case 1:
                nrx0ptr = &REG_NR10;
                nrx1ptr = &REG_NR11;
                nrx2ptr = &REG_NR12;
                nrx3ptr = &REG_NR13;
                nrx4ptr = &REG_NR14;
                M4A_PLAY_TIME(CgbSound, 0x30, 0x42, M4A_AT(CgbSound, 0x46), M4A_REACH(channels));
                M4A_PLAY_TIME(CgbSound, 0x46, 0x50, M4A_AT(CgbSound, 0x5A));
                M4A_PLAY_TIME(CgbSound, 0x5A, 0x6A, M4A_AT(CgbSound, 0xC0));
                M4A_PLAY_TIME(CgbSound, 0xC0, 0xC0, M4A_AT(CgbSound, 0xC2));
                break;
            case 2:
                nrx0ptr = (vu8 *)(REG_ADDR_NR10 + 1);
                nrx1ptr = &REG_NR21;
                nrx2ptr = &REG_NR22;
                nrx3ptr = &REG_NR23;
                nrx4ptr = &REG_NR24;
                M4A_PLAY_TIME(CgbSound, 0x30, 0x42, M4A_AT(CgbSound, 0x46), M4A_REACH(channels));
                M4A_PLAY_TIME(CgbSound, 0x46, 0x48, M4A_AT(CgbSound, 0x78));
                M4A_PLAY_TIME(CgbSound, 0x78, 0x80, M4A_AT(CgbSound, 0xB8));
                M4A_PLAY_TIME(CgbSound, 0xB8, 0xC0, M4A_AT(CgbSound, 0xC2));
                break;
            case 3:
                nrx0ptr = &REG_NR30;
                nrx1ptr = &REG_NR31;
                nrx2ptr = &REG_NR32;
                nrx3ptr = &REG_NR33;
                nrx4ptr = &REG_NR34;
                M4A_PLAY_TIME(CgbSound, 0x30, 0x42, M4A_AT(CgbSound, 0x46), M4A_REACH(channels));
                M4A_PLAY_TIME(CgbSound, 0x46, 0x4C, M4A_AT(CgbSound, 0x54));
                M4A_PLAY_TIME(CgbSound, 0x54, 0x56, M4A_AT(CgbSound, 0x90));
                M4A_PLAY_TIME(CgbSound, 0x90, 0xA0, M4A_AT(CgbSound, 0xC0));
                M4A_PLAY_TIME(CgbSound, 0xC0, 0xC0, M4A_AT(CgbSound, 0xC2));
                break;
            default:
                nrx0ptr = (vu8 *)(REG_ADDR_NR30 + 1);
                nrx1ptr = &REG_NR41;
                nrx2ptr = &REG_NR42;
                nrx3ptr = &REG_NR43;
                nrx4ptr = &REG_NR44;
                M4A_PLAY_TIME(CgbSound, 0x30, 0x42, M4A_AT(CgbSound, 0x46), M4A_REACH(channels));
                M4A_PLAY_TIME(CgbSound, 0x46, 0x4C, M4A_AT(CgbSound, 0x54));
                M4A_PLAY_TIME(CgbSound, 0x54, 0x58, M4A_AT(CgbSound, 0xB0));
                M4A_PLAY_TIME(CgbSound, 0xB0, 0xC0, M4A_AT(CgbSound, 0xC2));
                break;
        }

        // the channel's registers, which its frame keeps: the runs name them, so the stack's copy leaves them out, and a
        // struct a later function fills only in part can take them from there
        M4A_SAVED(8, gba_stack_address(M4A_REACH(nrx0ptr)));
        M4A_SAVED(12, gba_stack_address(M4A_REACH(nrx2ptr)));
        M4A_SAVED(16, gba_stack_address(M4A_REACH(nrx3ptr)));
        M4A_SAVED(20, gba_stack_address(M4A_REACH(nrx4ptr)));

        prevC15 = soundInfo->cgbCounter15;
        envelopeStepTimeAndDir = *nrx2ptr;
        M4A_PLAY_TIME(CgbSound, 0xC2, 0xD6,
                      M4A_AT(CgbSound, (channels->status & SOUND_CHANNEL_SF_START) ? 0xD8 : 0x1B6),
                      M4A_REACH(SOUND_INFO_PTR), M4A_REACH(nrx2ptr));

        /* 2. calculate envelope volume */
        if (channels->status & SOUND_CHANNEL_SF_START) {
            if (!(channels->status & SOUND_CHANNEL_SF_STOP)) {
                M4A_PLAY_TIME(CgbSound, 0xD8, 0xEE, M4A_AT(CgbSound, 0xF0));
                channels->status = SOUND_CHANNEL_SF_ENV_ATTACK;
                channels->data.cgb.cgbStatus = CGB_CHANNEL_MO_PIT | CGB_CHANNEL_MO_VOL;
                M4A_PLAY_TIME(CgbSound, 0xF0, 0xFC, M4A_AT(CgbModVol, 0),
                              M4A_REACH(channels), M4A_REACH(channels));
                CgbModVol(channels);
                switch (ch) {
                    case 1:
                        M4A_PLAY_TIME(CgbSound, 0xFE, 0x10A, M4A_AT(CgbSound, 0x122));
                        M4A_PLAY_TIME(CgbSound, 0x122, 0x124, M4A_AT(CgbSound, 0x126), M4A_REACH(channels));
                        M4A_SET(*nrx0ptr, channels->data.cgb.sweep);
#ifdef MATCHING
                    case 2:
                        M4A_SET(*nrx1ptr, ((intptr_t)channels->wav << 6) + channels->data.cgb.length);
                        goto init_env_step_time_dir;
#else
                        M4A_PLAY_TIME(CgbSound, 0x126, 0x12E, M4A_AT(CgbSound, 0x130),
                                      M4A_REACH(nrx0ptr), M4A_REACH(channels), M4A_REACH(channels));
                        M4A_SET(*nrx1ptr, ((intptr_t)channels->wav << 6) + channels->data.cgb.length);
                        M4A_PLAY_TIME(CgbSound, 0x130, 0x132, M4A_AT(CgbSound, 0x188), M4A_REACH(nrx1ptr));
                        goto init_env_step_time_dir;
                    case 2:
                        M4A_PLAY_TIME(CgbSound, 0xFE, 0x102, M4A_AT(CgbSound, 0x128));
                        M4A_PLAY_TIME(CgbSound, 0x128, 0x12E, M4A_AT(CgbSound, 0x130), M4A_REACH(channels), M4A_REACH(channels));
                        M4A_SET(*nrx1ptr, ((intptr_t)channels->wav << 6) + channels->data.cgb.length);
                        M4A_PLAY_TIME(CgbSound, 0x130, 0x132, M4A_AT(CgbSound, 0x188), M4A_REACH(nrx1ptr));
                        goto init_env_step_time_dir;
#endif
                    case 3:
                        M4A_PLAY_TIME(CgbSound, 0xFE, 0x106, M4A_AT(CgbSound, 0x11C));
                        M4A_PLAY_TIME(CgbSound, 0x11C, 0x11E, M4A_AT(CgbSound, 0x134));
                        if (channels->wav != channels->current) {
                            M4A_PLAY_TIME(CgbSound, 0x134, 0x13C, M4A_AT(CgbSound, 0x13E),
                                          M4A_REACH(channels), M4A_REACH(channels));
                            M4A_SET(*nrx0ptr, 0x40);
                            M4A_SET(REG_WAVE_RAM0, ((u32 *)channels->wav)[0]);
                            M4A_SET(REG_WAVE_RAM1, ((u32 *)channels->wav)[1]);
                            M4A_SET(REG_WAVE_RAM2, ((u32 *)channels->wav)[2]);
                            M4A_SET(REG_WAVE_RAM3, ((u32 *)channels->wav)[3]);
                            M4A_PLAY_TIME(CgbSound, 0x13E, 0x15A, M4A_AT(CgbSound, 0x15C), M4A_REACH(nrx0ptr),
                                          M4A_REACH(channels),
                                          M4A_REACH(&((u32 *)channels->wav)[0]), 0x04000090u,
                                          M4A_REACH(&((u32 *)channels->wav)[1]), 0x04000094u,
                                          M4A_REACH(&((u32 *)channels->wav)[2]), 0x04000098u,
                                          M4A_REACH(&((u32 *)channels->wav)[3]), 0x0400009Cu,
                                          M4A_REACH(channels));
                            channels->current = channels->wav;
                        } else {
                            M4A_PLAY_TIME(CgbSound, 0x134, 0x13A, M4A_AT(CgbSound, 0x15C),
                                          M4A_REACH(channels), M4A_REACH(channels));
                        }
                        M4A_PLAY_TIME(CgbSound, 0x15C, 0x15C, M4A_AT(CgbSound, 0x15E));
                        M4A_SET(*nrx0ptr, 0);
                        M4A_PLAY_TIME(CgbSound, 0x15E, 0x160, M4A_AT(CgbSound, 0x162), M4A_REACH(nrx0ptr), M4A_REACH(channels));
                        M4A_SET(*nrx1ptr, channels->data.cgb.length);
                        if (channels->data.cgb.length) {
                            M4A_PLAY_TIME(CgbSound, 0x162, 0x16C, M4A_AT(CgbSound, 0x196), M4A_REACH(nrx1ptr), M4A_REACH(channels));
                            channels->data.cgb.nrx4 = 0xC0;
                        } else {
                            M4A_PLAY_TIME(CgbSound, 0x162, 0x168, M4A_AT(CgbSound, 0x174), M4A_REACH(nrx1ptr), M4A_REACH(channels));
                            M4A_PLAY_TIME(CgbSound, 0x174, 0x17A, M4A_AT(CgbSound, 0x198), M4A_REACH(channels));
                            channels->data.cgb.nrx4 = 0x80;
                        }
                        break;
                    default:
                        M4A_PLAY_TIME(CgbSound, 0xFE, 0x106, M4A_AT(CgbSound, 0x11C));
                        M4A_PLAY_TIME(CgbSound, 0x11C, 0x120, M4A_AT(CgbSound, 0x17C));
                        M4A_PLAY_TIME(CgbSound, 0x17C, 0x17C, M4A_AT(CgbSound, 0x17E), M4A_REACH(channels));
                        M4A_SET(*nrx1ptr, channels->data.cgb.length);
                        M4A_PLAY_TIME(CgbSound, 0x17E, 0x184, M4A_AT(CgbSound, 0x186), M4A_REACH(nrx1ptr), M4A_REACH(channels));
                        M4A_SET(*nrx3ptr, (intptr_t)channels->wav << 3);
                        M4A_PLAY_TIME(CgbSound, 0x186, 0x186, M4A_AT(CgbSound, 0x188), M4A_REACH(nrx3ptr));
                    init_env_step_time_dir:
                        envelopeStepTimeAndDir = channels->data.cgb.attack + CGB_NRx2_ENV_DIR_INC;
                        if (channels->data.cgb.length) {
                            channels->data.cgb.nrx4 = 0x40;
                            M4A_PLAY_TIME(CgbSound, 0x188, 0x192, M4A_AT(CgbSound, 0x194),
                                          M4A_REACH(channels), M4A_REACH(channels));
                            M4A_PLAY_TIME(CgbSound, 0x194, 0x196, M4A_AT(CgbSound, 0x198), M4A_REACH(channels));
                        } else {
                            channels->data.cgb.nrx4 = 0x00;
                            M4A_PLAY_TIME(CgbSound, 0x188, 0x192, M4A_AT(CgbSound, 0x196),
                                          M4A_REACH(channels), M4A_REACH(channels));
                            M4A_PLAY_TIME(CgbSound, 0x196, 0x196, M4A_AT(CgbSound, 0x198), M4A_REACH(channels));
                        }
                        break;
                }
                channels->data.cgb.envelopeCtr = channels->data.cgb.attack;
                if ((s8)(channels->data.cgb.attack & mask)) {
                    M4A_PLAY_TIME(CgbSound, 0x198, 0x1AE, M4A_AT(CgbSound, 0x1B2),
                                  M4A_REACH(channels), M4A_REACH(channels));
                    channels->data.cgb.envelopeVol = 0;
                    M4A_PLAY_TIME(CgbSound, 0x1B2, 0x1B4, M4A_AT(CgbSound, 0x31C), M4A_REACH(channels));
                    goto envelope_step_complete;
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x198, 0x1B0, M4A_AT(CgbSound, 0x2EE),
                                  M4A_REACH(channels), M4A_REACH(channels));
                    // skip attack phase if attack is instantaneous (=0)
                    goto envelope_decay_start;
                }
            } else {
                M4A_PLAY_TIME(CgbSound, 0xD8, 0xEE, M4A_AT(CgbSound, 0x1DA));
                goto oscillator_off;
            }
        } else if (channels->status & SOUND_CHANNEL_SF_IEC) {
            channels->data.cgb.echoLen--;
            if ((s8)(channels->data.cgb.echoLen & mask) <= 0) {
                M4A_PLAY_TIME(CgbSound, 0x1B6, 0x1D6, M4A_AT(CgbSound, 0x1DA),
                              M4A_REACH(channels), M4A_REACH(channels));
            oscillator_off:
                M4A_PLAY_TIME(CgbSound, 0x1DA, 0x1E0, M4A_AT(CgbOscOff, 0));
                CgbOscOff(ch);
                channels->status = 0;
                M4A_PLAY_TIME(CgbSound, 0x1E2, 0x1E6, M4A_AT(CgbSound, 0x42C), M4A_REACH(channels));
                goto channel_complete;
            }
            M4A_PLAY_TIME(CgbSound, 0x1B6, 0x1D8, M4A_AT(CgbSound, 0x32E),
                          M4A_REACH(channels), M4A_REACH(channels));
            goto envelope_complete;
        } else if ((channels->status & SOUND_CHANNEL_SF_STOP) && (channels->status & SOUND_CHANNEL_SF_ENV)) {
            M4A_PLAY_TIME(CgbSound, 0x1B6, 0x1BC, M4A_AT(CgbSound, 0x1E8));
            M4A_PLAY_TIME(CgbSound, 0x1E8, 0x200, M4A_AT(CgbSound, 0x202));
            channels->status &= ~SOUND_CHANNEL_SF_ENV;
            channels->data.cgb.envelopeCtr = channels->data.cgb.release;
            if ((s8)(channels->data.cgb.release & mask)) {
                channels->data.cgb.cgbStatus |= CGB_CHANNEL_MO_VOL;
                if (ch != 3) {
                    M4A_PLAY_TIME(CgbSound, 0x202, 0x226, M4A_AT(CgbSound, 0x31C),
                                  M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                  M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                    envelopeStepTimeAndDir = channels->data.cgb.release | CGB_NRx2_ENV_DIR_DEC;
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x202, 0x220, M4A_AT(CgbSound, 0x31C),
                                  M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                  M4A_REACH(channels), M4A_REACH(channels));
                }
                goto envelope_step_complete;
            } else {
                M4A_PLAY_TIME(CgbSound, 0x202, 0x214, M4A_AT(CgbSound, 0x25A),
                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                goto envelope_pseudoecho_start;
            }
        } else {
            M4A_PLAY_TIME(CgbSound, 0x1B6, 0x1BC, M4A_AT(CgbSound, 0x1E8));
            if (channels->status & SOUND_CHANNEL_SF_STOP)
                M4A_PLAY_TIME(CgbSound, 0x1E8, 0x200, M4A_AT(CgbSound, 0x228));
            else
                M4A_PLAY_TIME(CgbSound, 0x1E8, 0x1F8, M4A_AT(CgbSound, 0x228));
        envelope_step_repeat:
            if (channels->data.cgb.envelopeCtr == 0) {
                if (ch == 3) {
                    channels->data.cgb.cgbStatus |= CGB_CHANNEL_MO_VOL;
                    M4A_PLAY_TIME(CgbSound, 0x228, 0x23E, M4A_AT(CgbModVol, 0),
                                  M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x228, 0x230, M4A_AT(CgbSound, 0x23A), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x23A, 0x23E, M4A_AT(CgbModVol, 0));
                }

                CgbModVol(channels);
                if ((channels->status & SOUND_CHANNEL_SF_ENV) == SOUND_CHANNEL_SF_ENV_RELEASE) {
                    channels->data.cgb.envelopeVol--;
                    if ((s8)(channels->data.cgb.envelopeVol & mask) <= 0) {
                        M4A_PLAY_TIME(CgbSound, 0x240, 0x258, M4A_AT(CgbSound, 0x25A),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                    envelope_pseudoecho_start:
                        channels->data.cgb.envelopeVol = ((channels->data.cgb.envelopeGoal * channels->data.cgb.echoVol) + 0xFF) >> 8;
                        if (channels->data.cgb.envelopeVol) {
                            channels->status |= SOUND_CHANNEL_SF_IEC;
                            channels->data.cgb.cgbStatus |= CGB_CHANNEL_MO_VOL;
                            if (ch != 3) {
                                M4A_PLAY_TIME(CgbSound, 0x25A, 0x288, M4A_AT(CgbSound, 0x32E),
                                              M4A_REACH(channels), M4A_REACH(channels), channels->data.cgb.envelopeGoal,
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels));
                                envelopeStepTimeAndDir = 0 | CGB_NRx2_ENV_DIR_INC;
                            } else {
                                M4A_PLAY_TIME(CgbSound, 0x25A, 0x282, M4A_AT(CgbSound, 0x32E),
                                              M4A_REACH(channels), M4A_REACH(channels), channels->data.cgb.envelopeGoal,
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels));
                            }
                            goto envelope_complete;
                        } else {
                            M4A_PLAY_TIME(CgbSound, 0x25A, 0x26E, M4A_AT(CgbSound, 0x1DA),
                                          M4A_REACH(channels), M4A_REACH(channels), channels->data.cgb.envelopeGoal,
                                          M4A_REACH(channels));
                            goto oscillator_off;
                        }
                    } else {
                        channels->data.cgb.envelopeCtr = channels->data.cgb.release;
                        M4A_PLAY_TIME(CgbSound, 0x240, 0x258, M4A_AT(CgbSound, 0x28A),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                        M4A_PLAY_TIME(CgbSound, 0x28A, 0x28C, M4A_AT(CgbSound, 0x31A), M4A_REACH(channels));
                        M4A_PLAY_TIME(CgbSound, 0x31A, 0x31A, M4A_AT(CgbSound, 0x31C), M4A_REACH(channels));
                    }
                } else if ((channels->status & SOUND_CHANNEL_SF_ENV) == SOUND_CHANNEL_SF_ENV_SUSTAIN) {
                    M4A_PLAY_TIME(CgbSound, 0x240, 0x248, M4A_AT(CgbSound, 0x28E), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x28E, 0x290, M4A_AT(CgbSound, 0x292));
                envelope_sustain:
                    channels->data.cgb.envelopeVol = channels->data.cgb.sustainGoal;
                    channels->data.cgb.envelopeCtr = 7;
                    M4A_PLAY_TIME(CgbSound, 0x292, 0x298, M4A_AT(CgbSound, 0x31A),
                                  M4A_REACH(channels), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x31A, 0x31A, M4A_AT(CgbSound, 0x31C), M4A_REACH(channels));
                } else if ((channels->status & SOUND_CHANNEL_SF_ENV) == SOUND_CHANNEL_SF_ENV_DECAY) {
                    int envelopeVol, sustainGoal;

                    M4A_PLAY_TIME(CgbSound, 0x240, 0x248, M4A_AT(CgbSound, 0x28E), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x28E, 0x290, M4A_AT(CgbSound, 0x29A));
                    channels->data.cgb.envelopeVol--;
                    envelopeVol = (s8)(channels->data.cgb.envelopeVol & mask);
                    sustainGoal = (s8)(channels->data.cgb.sustainGoal);
                    if (envelopeVol <= sustainGoal) {
                        M4A_PLAY_TIME(CgbSound, 0x29A, 0x2B0, M4A_AT(CgbSound, 0x2B2),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                    envelope_sustain_start:
                        if (channels->data.cgb.sustain == 0) {
                            channels->status &= ~SOUND_CHANNEL_SF_ENV;
                            M4A_PLAY_TIME(CgbSound, 0x2B2, 0x2C0, M4A_AT(CgbSound, 0x25A),
                                          M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                            goto envelope_pseudoecho_start;
                        } else {
                            channels->status--;
                            channels->data.cgb.cgbStatus |= CGB_CHANNEL_MO_VOL;
                            if (ch != 3) {
                                M4A_PLAY_TIME(CgbSound, 0x2B2, 0x2B6, M4A_AT(CgbSound, 0x2C2), M4A_REACH(channels));
                                M4A_PLAY_TIME(CgbSound, 0x2C2, 0x2D8, M4A_AT(CgbSound, 0x292),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                                envelopeStepTimeAndDir = 0 | CGB_NRx2_ENV_DIR_INC;
                            } else {
                                M4A_PLAY_TIME(CgbSound, 0x2B2, 0x2B6, M4A_AT(CgbSound, 0x2C2), M4A_REACH(channels));
                                M4A_PLAY_TIME(CgbSound, 0x2C2, 0x2D2, M4A_AT(CgbSound, 0x292),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                            }
                            goto envelope_sustain;
                        }
                    } else {
                        channels->data.cgb.envelopeCtr = channels->data.cgb.decay;
                        M4A_PLAY_TIME(CgbSound, 0x29A, 0x2B0, M4A_AT(CgbSound, 0x2DA),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                        M4A_PLAY_TIME(CgbSound, 0x2DA, 0x2DC, M4A_AT(CgbSound, 0x31A), M4A_REACH(channels));
                        M4A_PLAY_TIME(CgbSound, 0x31A, 0x31A, M4A_AT(CgbSound, 0x31C), M4A_REACH(channels));
                    }
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x240, 0x248, M4A_AT(CgbSound, 0x28E), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x28E, 0x290, M4A_AT(CgbSound, 0x29A));
                    M4A_PLAY_TIME(CgbSound, 0x29A, 0x29C, M4A_AT(CgbSound, 0x2DE));
                    channels->data.cgb.envelopeVol++;
                    if ((u8)(channels->data.cgb.envelopeVol & mask) >= channels->data.cgb.envelopeGoal) {
                        M4A_PLAY_TIME(CgbSound, 0x2DE, 0x2EC, M4A_AT(CgbSound, 0x2EE),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                    envelope_decay_start:
                        channels->status--;
                        channels->data.cgb.envelopeCtr = channels->data.cgb.decay;
                        if ((u8)(channels->data.cgb.envelopeCtr & mask)) {
                            channels->data.cgb.cgbStatus |= CGB_CHANNEL_MO_VOL;
                            channels->data.cgb.envelopeVol = channels->data.cgb.envelopeGoal;
                            if (ch != 3) {
                                M4A_PLAY_TIME(CgbSound, 0x2EE, 0x316, M4A_AT(CgbSound, 0x31C),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                                envelopeStepTimeAndDir = channels->data.cgb.decay | CGB_NRx2_ENV_DIR_DEC;
                            } else {
                                M4A_PLAY_TIME(CgbSound, 0x2EE, 0x310, M4A_AT(CgbSound, 0x31C),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels),
                                              M4A_REACH(channels), M4A_REACH(channels));
                            }
                        } else {
                            M4A_PLAY_TIME(CgbSound, 0x2EE, 0x300, M4A_AT(CgbSound, 0x2B2),
                                          M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                            goto envelope_sustain_start;
                        }
                    } else {
                        channels->data.cgb.envelopeCtr = channels->data.cgb.attack;
                        M4A_PLAY_TIME(CgbSound, 0x2DE, 0x2EC, M4A_AT(CgbSound, 0x318),
                                      M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
                        M4A_PLAY_TIME(CgbSound, 0x318, 0x31A, M4A_AT(CgbSound, 0x31C),
                                      M4A_REACH(channels), M4A_REACH(channels));
                    }
                }
            } else {
                M4A_PLAY_TIME(CgbSound, 0x228, 0x22C, M4A_AT(CgbSound, 0x31C), M4A_REACH(channels));
            }
        }

    envelope_step_complete:
        // every 15 frames, envelope calculation has to be done twice
        // to keep up with the hardware envelope rate (1/64 s)
        channels->data.cgb.envelopeCtr--;
        if (prevC15 == 0) {
            M4A_PLAY_TIME(CgbSound, 0x31C, 0x32C, M4A_AT(CgbSound, 0x228),
                          M4A_REACH(channels), M4A_REACH(channels));
            prevC15--;
            goto envelope_step_repeat;
        }
        M4A_PLAY_TIME(CgbSound, 0x31C, 0x326, M4A_AT(CgbSound, 0x32E),
                      M4A_REACH(channels), M4A_REACH(channels));

    envelope_complete:
        /* 3. apply pitch to HW registers */
        if (channels->data.cgb.cgbStatus & CGB_CHANNEL_MO_PIT) {
            if (ch < 4 && (channels->type & TONEDATA_TYPE_FIX)) {
                int dac_pwm_rate = REG_SOUNDBIAS_H;

                M4A_PLAY_TIME(CgbSound, 0x32E, 0x34C, M4A_AT(CgbSound, dac_pwm_rate < 0x40 ? 0x34E : 0x360),
                              M4A_REACH(channels), M4A_REACH(channels), 0x04000089u);
                if (dac_pwm_rate < 0x40) { // if PWM rate = 32768 Hz
                    channels->data.cgb.freq = (channels->data.cgb.freq + 2) & 0x7fc;
                    M4A_PLAY_TIME(CgbSound, 0x34E, 0x354, M4A_AT(CgbSound, 0x36A), M4A_REACH(channels));
                    M4A_PLAY_TIME(CgbSound, 0x36A, 0x36C, M4A_AT(CgbSound, 0x36E), M4A_REACH(channels));
                } else if (dac_pwm_rate < 0x80) { // if PWM rate = 65536 Hz
                    channels->data.cgb.freq = (channels->data.cgb.freq + 1) & 0x7fe;
                    M4A_PLAY_TIME(CgbSound, 0x360, 0x36C, M4A_AT(CgbSound, 0x36E),
                                  M4A_REACH(channels), M4A_REACH(channels));
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x360, 0x362, M4A_AT(CgbSound, 0x36E));
                }
            } else {
                M4A_PLAY_TIME(CgbSound, 0x32E, ch < 4 ? 0x344 : 0x33A, M4A_AT(CgbSound, 0x36E), M4A_REACH(channels));
            }

            // each register is written when the original's store of it runs, as the chip goes on between two: a voice
            // whose pitch is half written keeps the mixed one for the cycles to the other half
            if (ch != 4) {
                M4A_PLAY_TIME(CgbSound, 0x36E, 0x374, M4A_AT(CgbSound, 0x376), M4A_REACH(channels));
                M4A_SET(*nrx3ptr, channels->data.cgb.freq);
                M4A_PLAY_TIME(CgbSound, 0x376, 0x378, M4A_AT(CgbSound, 0x38E), M4A_REACH(nrx3ptr));
            } else {
                M4A_PLAY_TIME(CgbSound, 0x36E, 0x370, M4A_AT(CgbSound, 0x380));
                M4A_PLAY_TIME(CgbSound, 0x380, 0x38A, M4A_AT(CgbSound, 0x38C), M4A_REACH(nrx3ptr), M4A_REACH(channels));
                M4A_SET(*nrx3ptr, (*nrx3ptr & 0x08) | channels->data.cgb.freq);
                M4A_PLAY_TIME(CgbSound, 0x38C, 0x38C, M4A_AT(CgbSound, 0x38E), M4A_REACH(nrx3ptr));
            }
            M4A_PLAY_TIME(CgbSound, 0x38E, 0x3A2, M4A_AT(CgbSound, 0x3A4),
                          M4A_REACH(channels), M4A_REACH(channels), M4A_REACH(channels));
            channels->data.cgb.nrx4 = (channels->data.cgb.nrx4 & 0xC0) + (*((u8 *)(&channels->data.cgb.freq) + 1));
            M4A_SET(*nrx4ptr, (s8)(channels->data.cgb.nrx4 & mask));
            M4A_PLAY_TIME(CgbSound, 0x3A4, 0x3A4, M4A_AT(CgbSound, 0x3A6), M4A_REACH(nrx4ptr));
        } else {
            M4A_PLAY_TIME(CgbSound, 0x32E, 0x336, M4A_AT(CgbSound, 0x3A6), M4A_REACH(channels));
        }

        /* 4. apply envelope & volume to HW registers */
        if (channels->data.cgb.cgbStatus & CGB_CHANNEL_MO_VOL) {
            M4A_PLAY_TIME(CgbSound, 0x3A6, 0x3BA, M4A_AT(CgbSound, 0x3BC),
                          M4A_REACH(channels), 0x04000081u, M4A_REACH(channels), M4A_REACH(channels));
            M4A_SET(REG_NR51, (REG_NR51 & ~channels->data.cgb.panMask) | channels->data.cgb.pan);
            M4A_PLAY_TIME(CgbSound, 0x3BC, 0x3C0, M4A_AT(CgbSound, ch == 3 ? 0x3C2 : 0x3F8), 0x04000081u);
            if (ch == 3) {
                M4A_PLAY_TIME(CgbSound, 0x3C2, 0x3CA, M4A_AT(CgbSound, 0x3CC),
                              M4A_REACH(channels), M4A_REACH(&gCgb3Vol[channels->data.cgb.envelopeVol]));
                M4A_SET(*nrx2ptr, gCgb3Vol[channels->data.cgb.envelopeVol]);
                if (channels->data.cgb.nrx4 & 0x80) {
                    M4A_PLAY_TIME(CgbSound, 0x3CC, 0x3DA, M4A_AT(CgbSound, 0x3DC), M4A_REACH(nrx2ptr), M4A_REACH(channels));
                    M4A_SET(*nrx0ptr, 0x80);
                    M4A_PLAY_TIME(CgbSound, 0x3DC, 0x3E0, M4A_AT(CgbSound, 0x3E2), M4A_REACH(nrx0ptr), M4A_REACH(channels));
                    M4A_SET(*nrx4ptr, channels->data.cgb.nrx4);
                    channels->data.cgb.nrx4 &= 0x7f;
                    M4A_PLAY_TIME(CgbSound, 0x3E2, 0x3EC, M4A_AT(CgbSound, 0x42C),
                                  M4A_REACH(nrx4ptr), M4A_REACH(channels), M4A_REACH(channels));
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x3CC, 0x3D8, M4A_AT(CgbSound, 0x42C), M4A_REACH(nrx2ptr), M4A_REACH(channels));
                }
            } else {
                u32 envMask = 0xF;
                M4A_PLAY_TIME(CgbSound, 0x3F8, 0x406, M4A_AT(CgbSound, 0x408), M4A_REACH(channels));
                M4A_SET(*nrx2ptr, (envelopeStepTimeAndDir & envMask) + (channels->data.cgb.envelopeVol << 4));
                M4A_PLAY_TIME(CgbSound, 0x408, 0x410, M4A_AT(CgbSound, 0x412), M4A_REACH(nrx2ptr), M4A_REACH(channels));
                M4A_SET(*nrx4ptr, channels->data.cgb.nrx4 | 0x80);
                if (ch == 1 && !(*nrx0ptr & 0x08)) {
                    M4A_PLAY_TIME(CgbSound, 0x412, 0x428, M4A_AT(CgbSound, 0x42A),
                                  M4A_REACH(nrx4ptr), M4A_REACH(nrx0ptr), M4A_REACH(channels));
                    M4A_SET(*nrx4ptr, channels->data.cgb.nrx4 | 0x80);
                    M4A_PLAY_TIME(CgbSound, 0x42A, 0x42A, M4A_AT(CgbSound, 0x42C), M4A_REACH(nrx4ptr));
                } else {
                    M4A_PLAY_TIME(CgbSound, 0x412, ch == 1 ? 0x422 : 0x416, M4A_AT(CgbSound, 0x42C), M4A_REACH(nrx4ptr));
                }
            }
        } else {
            M4A_PLAY_TIME(CgbSound, 0x3A6, 0x3AE, M4A_AT(CgbSound, 0x42C), M4A_REACH(channels));
        }

    channel_complete:
        channels->data.cgb.cgbStatus = 0;
        M4A_PLAY_TIME(CgbSound, 0x42C, 0x42E, M4A_AT(CgbSound, 0x430), M4A_REACH(channels));
    }
    M4A_TIME(CgbSound, 0x430, 0x436, M4A_AT(CgbSound, 0x43A));
    M4A_TIME(CgbSound, 0x43A, 0x448, M4A_BACK);
}

void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo)
{
    if (mplayInfo->lockStatus == ID_NUMBER) {
        mplayInfo->lockStatus++;
        mplayInfo->tempoScale = tempo;
        mplayInfo->tempoInterval = (mplayInfo->tempoRawBPM * mplayInfo->tempoScale) >> 8;
        mplayInfo->lockStatus = ID_NUMBER;
    }
}

#if defined(M4A_TIMED) && defined(ADDRESS_m4aMPlayVolumeControl)
#define VOLUME_TIME(from, to, next, ...) M4A_TIME(m4aMPlayVolumeControl, from, to, next, ##__VA_ARGS__)
#else
#define VOLUME_TIME(from, to, next, ...)
#endif

void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume)
{
    s32 i;
    u32 bit;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER) {
        VOLUME_TIME(0x0, 0x16, M4A_AT(m4aMPlayVolumeControl, 0x58), M4A_REACH(mplayInfo));
        VOLUME_TIME(0x58, 0x62, M4A_BACK);
        return;
    }
    VOLUME_TIME(0x0, 0x16, M4A_AT(m4aMPlayVolumeControl, 0x18), M4A_REACH(mplayInfo));

    mplayInfo->lockStatus++;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    bit = 1;
    // the loop's first turn has its 128, the volume's quarter and its 3 set before it
    VOLUME_TIME(0x18, i > 0 ? 0x2E : 0x24, M4A_AT(m4aMPlayVolumeControl, i > 0 ? 0x30 : 0x54), M4A_REACH(mplayInfo),
                 M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));

    while (i > 0) {
        VOLUME_TIME(0x30, 0x36, M4A_AT(m4aMPlayVolumeControl, (trackBits & bit) ? 0x38 : 0x4A));
        if (trackBits & bit) {
            VOLUME_TIME(0x38, 0x40, M4A_AT(m4aMPlayVolumeControl, (track->status & MPT_FLG_EXIST) ? 0x42 : 0x4A), M4A_REACH(track));
            if (track->status & MPT_FLG_EXIST) {
                track->volPublic = volume / 4;
                track->status |= MPT_FLG_VOLCHG;
                VOLUME_TIME(0x42, 0x48, M4A_AT(m4aMPlayVolumeControl, 0x4A), M4A_REACH(track), M4A_REACH(track));
            }
        }

        i--;
        track++;
        bit <<= 1;
        VOLUME_TIME(0x4A, 0x52, M4A_AT(m4aMPlayVolumeControl, i > 0 ? 0x30 : 0x54));
    }

    mplayInfo->lockStatus = ID_NUMBER;
    VOLUME_TIME(0x54, 0x62, M4A_BACK, M4A_REACH(mplayInfo));
}

void m4aMPlayPitchControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s16 pitch)
{
    s32 i;
    u32 bit;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER)
        return;

    mplayInfo->lockStatus++;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    bit = 1;

    while (i > 0) {
        if (trackBits & bit) {
            if (track->status & MPT_FLG_EXIST) {
                track->keyShiftPublic = pitch >> 8;
                track->pitchPublic = pitch;
                track->status |= MPT_FLG_PITCHG;
            }
        }

        i--;
        track++;
        bit <<= 1;
    }

    mplayInfo->lockStatus = ID_NUMBER;
}

#if defined(M4A_TIMED) && defined(ADDRESS_m4aMPlayPanpotControl)
#define PANPOT_TIME(from, to, next, ...) M4A_TIME(m4aMPlayPanpotControl, from, to, next, ##__VA_ARGS__)
#else
#define PANPOT_TIME(from, to, next, ...)
#endif

void m4aMPlayPanpotControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s8 pan)
{
    s32 i;
    u32 bit;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER) {
        PANPOT_TIME(0x0, 0x18, M4A_AT(m4aMPlayPanpotControl, 0x58), M4A_REACH(mplayInfo));
        PANPOT_TIME(0x58, 0x62, M4A_BACK);
        return;
    }
    PANPOT_TIME(0x0, 0x18, M4A_AT(m4aMPlayPanpotControl, 0x1A), M4A_REACH(mplayInfo));

    mplayInfo->lockStatus++;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    bit = 1;
    // the loop's first turn has its 128 and its 3 set before it
    PANPOT_TIME(0x1A, i > 0 ? 0x2E : 0x26, M4A_AT(m4aMPlayPanpotControl, i > 0 ? 0x30 : 0x54), M4A_REACH(mplayInfo),
                 M4A_REACH(mplayInfo), M4A_REACH(mplayInfo));

    while (i > 0) {
        PANPOT_TIME(0x30, 0x36, M4A_AT(m4aMPlayPanpotControl, (trackBits & bit) ? 0x38 : 0x4A));
        if (trackBits & bit) {
            PANPOT_TIME(0x38, 0x40, M4A_AT(m4aMPlayPanpotControl, (track->status & MPT_FLG_EXIST) ? 0x42 : 0x4A), M4A_REACH(track));
            if (track->status & MPT_FLG_EXIST) {
                track->panPublic = pan;
                track->status |= MPT_FLG_VOLCHG;
                PANPOT_TIME(0x42, 0x48, M4A_AT(m4aMPlayPanpotControl, 0x4A), M4A_REACH(track), M4A_REACH(track));
            }
        }

        i--;
        track++;
        bit <<= 1;
        PANPOT_TIME(0x4A, 0x52, M4A_AT(m4aMPlayPanpotControl, i > 0 ? 0x30 : 0x54));
    }

    mplayInfo->lockStatus = ID_NUMBER;
    PANPOT_TIME(0x54, 0x62, M4A_BACK, M4A_REACH(mplayInfo));
}

void ClearModM(struct MP2KTrack *track)
{
    track->lfoSpeedCounter = 0;
    track->modCalculated = 0;

    if (track->modType == 0)
        track->status |= MPT_FLG_PITCHG;
    else
        track->status |= MPT_FLG_VOLCHG;
}

void m4aMPlayModDepthSet(struct MP2KPlayerState *mplayInfo, u16 trackBits, u8 modDepth)
{
    s32 i;
    u32 bit;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER)
        return;

    mplayInfo->lockStatus++;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    bit = 1;

    while (i > 0) {
        if (trackBits & bit) {
            if (track->status & MPT_FLG_EXIST) {
                track->modDepth = modDepth;

                if (!track->modDepth)
                    ClearModM(track);
            }
        }

        i--;
        track++;
        bit <<= 1;
    }

    mplayInfo->lockStatus = ID_NUMBER;
}

void m4aMPlayLFOSpeedSet(struct MP2KPlayerState *mplayInfo, u16 trackBits, u8 lfoSpeed)
{
    s32 i;
    u32 bit;
    struct MP2KTrack *track;

    if (mplayInfo->lockStatus != ID_NUMBER)
        return;

    mplayInfo->lockStatus++;

    i = mplayInfo->trackCount;
    track = mplayInfo->tracks;
    bit = 1;

    while (i > 0) {
        if (trackBits & bit) {
            if (track->status & MPT_FLG_EXIST) {
                track->lfoSpeed = lfoSpeed;

                if (!track->lfoSpeed)
                    ClearModM(track);
            }
        }

        i--;
        track++;
        bit <<= 1;
    }

    mplayInfo->lockStatus = ID_NUMBER;
}

#define MEMACC_COND_JUMP(cond)                                                                                                             \
    if (cond)                                                                                                                              \
        goto cond_true;                                                                                                                    \
    else                                                                                                                                   \
        goto cond_false;

void MP2K_event_memacc(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    u32 op;
    u8 *addr;
    u8 data;

    op = *track->cmdPtr;
    track->cmdPtr++;

    addr = mplayInfo->memAccArea + *track->cmdPtr;
    track->cmdPtr++;

    data = *track->cmdPtr;
    track->cmdPtr++;

    switch (op) {
        case 0:
            *addr = data;
            return;
        case 1:
            *addr += data;
            return;
        case 2:
            *addr -= data;
            return;
        case 3:
            *addr = mplayInfo->memAccArea[data];
            return;
        case 4:
            *addr += mplayInfo->memAccArea[data];
            return;
        case 5:
            *addr -= mplayInfo->memAccArea[data];
            return;
        case 6:
            MEMACC_COND_JUMP(*addr == data)
            return;
        case 7:
            MEMACC_COND_JUMP(*addr != data)
            return;
        case 8:
            MEMACC_COND_JUMP(*addr > data)
            return;
        case 9:
            MEMACC_COND_JUMP(*addr >= data)
            return;
        case 10:
            MEMACC_COND_JUMP(*addr <= data)
            return;
        case 11:
            MEMACC_COND_JUMP(*addr < data)
            return;
        case 12:
            MEMACC_COND_JUMP(*addr == mplayInfo->memAccArea[data])
            return;
        case 13:
            MEMACC_COND_JUMP(*addr != mplayInfo->memAccArea[data])
            return;
        case 14:
            MEMACC_COND_JUMP(*addr > mplayInfo->memAccArea[data])
            return;
        case 15:
            MEMACC_COND_JUMP(*addr >= mplayInfo->memAccArea[data])
            return;
        case 16:
            MEMACC_COND_JUMP(*addr <= mplayInfo->memAccArea[data])
            return;
        case 17:
            MEMACC_COND_JUMP(*addr < mplayInfo->memAccArea[data])
            return;
        default:
            return;
    }

cond_true : {
    {
        void (*func)(struct MP2KPlayerState *, struct MP2KTrack *) = *(&gMPlayJumpTable[1]);
        func(mplayInfo, track);
    }
    return;
}

cond_false:
    track->cmdPtr += sizeof(uintptr_t);
}

void MP2K_event_xcmd(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    u32 n = *track->cmdPtr;
    track->cmdPtr++;

    gXcmdTable[n](mplayInfo, track);
}

void MP2K_event_xxx(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    void (*func)(struct MP2KPlayerState *, struct MP2KTrack *) = *(&gMPlayJumpTable[0]);
    func(mplayInfo, track);
}

void MP2K_event_xwave(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    union {
        u8 *a;
        u8 d[sizeof(uintptr_t)];
    } u;

    u.d[0] = *(track->cmdPtr + 0);
    u.d[1] = *(track->cmdPtr + 1);
    u.d[2] = *(track->cmdPtr + 2);
    u.d[3] = *(track->cmdPtr + 3);
    track->voicegroup.data.sound.wav = (struct WaveData *)u.a;
    track->cmdPtr += sizeof(uintptr_t);
}

void MP2K_event_xtype(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.type = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xatta(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.data.sound.attack = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xdeca(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.data.sound.decay = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xsust(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.data.sound.sustain = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xrele(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.data.sound.release = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xiecv(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->echoVolume = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xiecl(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->echoLength = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xleng(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.cgbLength = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_xswee(struct MP2KPlayerState *mplayInfo, struct MP2KTrack *track)
{
    track->voicegroup.pan_sweep = *track->cmdPtr;
    track->cmdPtr++;
}

void MP2K_event_null(void) { }
