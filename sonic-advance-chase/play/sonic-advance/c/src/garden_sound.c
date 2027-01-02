// The garden's sound engine. Its program was given the same library the cartridge has, m4a (kit/gba/c/lib/m4a), linked at
// addresses of its own, with its own players, songs and work memory: this is the library's C a second time, each function
// under a name of its own, which the comment above it heads as it would its definition (tools/README.md, Shared
// libraries).

/** Garden_umul3232H32, 0x0200B94C: the library's umul3232H32. */
#define umul3232H32 Garden_umul3232H32
/** Garden_SoundMain, 0x0200B95C to 0x0200B96E: the library's SoundMain. */
#define SoundMain Garden_SoundMain
/** Garden_SoundMainRAM, 0x0200B9E0: the library's SoundMainRAM. */
#define SoundMainRAM Garden_SoundMainRAM
/** Garden_SoundMainBTM, 0x0200BD84: the library's SoundMainBTM. */
#define SoundMainBTM Garden_SoundMainBTM
/** Garden_MP2KClearChain, 0x0200BD9C: the library's MP2KClearChain. */
#define MP2KClearChain Garden_MP2KClearChain
/** Garden_MP2K_event_fine, 0x0200BDBC: the library's MP2K_event_fine. */
#define MP2K_event_fine Garden_MP2K_event_fine
/** Garden_MPlayJumpTableCopy, 0x0200BDEC: the library's MPlayJumpTableCopy. */
#define MPlayJumpTableCopy Garden_MPlayJumpTableCopy
/** Garden_ldrb_r3_r2, 0x0200BE04: the library's ldrb_r3_r2. */
#define ldrb_r3_r2 Garden_ldrb_r3_r2
/** Garden_chk_adr_r2, 0x0200BE06: the library's chk_adr_r2. */
#define chk_adr_r2 Garden_chk_adr_r2
/** Garden_ld_r3_tp_adr_i, 0x0200BE20: the library's ld_r3_tp_adr_i. */
#define ld_r3_tp_adr_i Garden_ld_r3_tp_adr_i
/** Garden_MP2K_event_goto, 0x0200BE2C: the library's MP2K_event_goto. */
#define MP2K_event_goto Garden_MP2K_event_goto
/** Garden_MP2K_event_patt, 0x0200BE4C: the library's MP2K_event_patt. */
#define MP2K_event_patt Garden_MP2K_event_patt
/** Garden_MP2K_event_pend, 0x0200BE68: the library's MP2K_event_pend. */
#define MP2K_event_pend Garden_MP2K_event_pend
/** Garden_MP2K_event_rept, 0x0200BE7C: the library's MP2K_event_rept. */
#define MP2K_event_rept Garden_MP2K_event_rept
/** Garden_MP2K_event_prio, 0x0200BEAC: the library's MP2K_event_prio. */
#define MP2K_event_prio Garden_MP2K_event_prio
/** Garden_MP2K_event_tempo, 0x0200BEB8: the library's MP2K_event_tempo. */
#define MP2K_event_tempo Garden_MP2K_event_tempo
/** Garden_MP2K_event_keysh, 0x0200BECC: the library's MP2K_event_keysh. */
#define MP2K_event_keysh Garden_MP2K_event_keysh
/** Garden_MP2K_event_voice, 0x0200BEE0: the library's MP2K_event_voice. */
#define MP2K_event_voice Garden_MP2K_event_voice
/** Garden_MP2K_event_vol, 0x0200BF10: the library's MP2K_event_vol. */
#define MP2K_event_vol Garden_MP2K_event_vol
/** Garden_MP2K_event_pan, 0x0200BF24: the library's MP2K_event_pan. */
#define MP2K_event_pan Garden_MP2K_event_pan
/** Garden_MP2K_event_bend, 0x0200BF38: the library's MP2K_event_bend. */
#define MP2K_event_bend Garden_MP2K_event_bend
/** Garden_MP2K_event_bendr, 0x0200BF4C: the library's MP2K_event_bendr. */
#define MP2K_event_bendr Garden_MP2K_event_bendr
/** Garden_MP2K_event_lfodl, 0x0200BF60: the library's MP2K_event_lfodl. */
#define MP2K_event_lfodl Garden_MP2K_event_lfodl
/** Garden_MP2K_event_modt, 0x0200BF6C: the library's MP2K_event_modt. */
#define MP2K_event_modt Garden_MP2K_event_modt
/** Garden_MP2K_event_tune, 0x0200BF84: the library's MP2K_event_tune. */
#define MP2K_event_tune Garden_MP2K_event_tune
/** Garden_MP2K_event_port, 0x0200BF98: the library's MP2K_event_port. */
#define MP2K_event_port Garden_MP2K_event_port
/** GardenSoundVSync, 0x0200BFB0: the library's m4aSoundVSync. */
#define m4aSoundVSync GardenSoundVSync
/** Garden_MP2KPlayerMain, 0x0200BFFC: the library's MP2KPlayerMain. */
#define MP2KPlayerMain Garden_MP2KPlayerMain
/** Garden_TrackStop, 0x0200C264: the library's TrackStop. */
#define TrackStop Garden_TrackStop
/** Garden_ChnVolSetAsm, 0x0200C2A8: the library's ChnVolSetAsm. */
#define ChnVolSetAsm Garden_ChnVolSetAsm
/** Garden_MP2K_event_nxx, 0x0200C2D8: the library's MP2K_event_nxx. */
#define MP2K_event_nxx Garden_MP2K_event_nxx
/** Garden_MP2K_event_endtie, 0x0200C4D8: the library's MP2K_event_endtie. */
#define MP2K_event_endtie Garden_MP2K_event_endtie
/** Garden_clear_modM, 0x0200C518: the library's clear_modM. */
#define clear_modM Garden_clear_modM
/** Garden_ld_r3_tp_adr_i_unchecked, 0x0200C534: the library's ld_r3_tp_adr_i_unchecked. */
#define ld_r3_tp_adr_i_unchecked Garden_ld_r3_tp_adr_i_unchecked
/** Garden_MP2K_event_lfos, 0x0200C540: the library's MP2K_event_lfos. */
#define MP2K_event_lfos Garden_MP2K_event_lfos
/** Garden_MP2K_event_mod, 0x0200C554: the library's MP2K_event_mod. */
#define MP2K_event_mod Garden_MP2K_event_mod
/** Garden_MidiKeyToFreq, 0x0200C568: the library's MidiKeyToFreq. */
#define MidiKeyToFreq Garden_MidiKeyToFreq
// a function of the library's own, which nothing calls
#define UnusedFunc Garden_UnusedFunc
/** Garden_MPlayContinue, 0x0200C5D0: the library's MPlayContinue. */
#define MPlayContinue Garden_MPlayContinue
/** Garden_MPlayFadeOut, 0x0200C5EC: the library's MPlayFadeOut. */
#define MPlayFadeOut Garden_MPlayFadeOut
/** GardenSoundOpen, 0x0200C60C: the library's m4aSoundInit. */
#define m4aSoundInit GardenSoundOpen
/** GardenSoundMain, 0x0200C684: the library's m4aSoundMain. */
#define m4aSoundMain GardenSoundMain
/** GardenSongStart, 0x0200C690: the library's m4aSongNumStart. */
#define m4aSongNumStart GardenSongStart
/** Garden_m4aSongNumStartOrChange, 0x0200C6BC: the library's m4aSongNumStartOrChange. */
#define m4aSongNumStartOrChange Garden_m4aSongNumStartOrChange
/** GardenSongContinue, 0x0200C708: the library's m4aSongNumStartOrContinue. */
#define m4aSongNumStartOrContinue GardenSongContinue
/** GardenSongStop, 0x0200C75C: the library's m4aSongNumStop. */
#define m4aSongNumStop GardenSongStop
/** Garden_m4aSongNumContinue, 0x0200C790: the library's m4aSongNumContinue. */
#define m4aSongNumContinue Garden_m4aSongNumContinue
/** GardenSongsStop, 0x0200C7C4: the library's m4aMPlayAllStop. */
#define m4aMPlayAllStop GardenSongsStop
/** Garden_m4aMPlayContinue, 0x0200C7F0: the library's m4aMPlayContinue. */
#define m4aMPlayContinue Garden_m4aMPlayContinue
/** GardenSongsContinue, 0x0200C7FC: the library's m4aMPlayAllContinue. */
#define m4aMPlayAllContinue GardenSongsContinue
/** GardenSongFadeOut, 0x0200C828: the library's m4aMPlayFadeOut. */
#define m4aMPlayFadeOut GardenSongFadeOut
/** Garden_m4aMPlayFadeOutTemporarily, 0x0200C838: the library's m4aMPlayFadeOutTemporarily. */
#define m4aMPlayFadeOutTemporarily Garden_m4aMPlayFadeOutTemporarily
/** Garden_m4aMPlayFadeIn, 0x0200C858: the library's m4aMPlayFadeIn. */
#define m4aMPlayFadeIn Garden_m4aMPlayFadeIn
/** Garden_m4aMPlayImmInit, 0x0200C880: the library's m4aMPlayImmInit. */
#define m4aMPlayImmInit Garden_m4aMPlayImmInit
/** Garden_MPlayExtender, 0x0200C8C8: the library's MPlayExtender. */
#define MPlayExtender Garden_MPlayExtender
/** Garden_MusicPlayerJumpTableCopy, 0x0200C9E0: the library's MusicPlayerJumpTableCopy. */
#define MusicPlayerJumpTableCopy Garden_MusicPlayerJumpTableCopy
/** Garden_ClearChain, 0x0200C9E4: the library's ClearChain. */
#define ClearChain Garden_ClearChain
/** Garden_Clear64byte, 0x0200C9F8: the library's Clear64byte. */
#define Clear64byte Garden_Clear64byte
/** Garden_SoundInit, 0x0200CA0C: the library's SoundInit. */
#define SoundInit Garden_SoundInit
/** Garden_SampleFreqSet, 0x0200CB04: the library's SampleFreqSet. */
#define SampleFreqSet Garden_SampleFreqSet
/** Garden_m4aSoundMode, 0x0200CBA8: the library's m4aSoundMode. */
#define m4aSoundMode Garden_m4aSoundMode
/** Garden_SoundClear, 0x0200CC40: the library's SoundClear. */
#define SoundClear Garden_SoundClear
/** GardenSoundVSyncOff, 0x0200CC94: the library's m4aSoundVSyncOff. */
#define m4aSoundVSyncOff GardenSoundVSyncOff
/** GardenSoundVSyncOn, 0x0200CD10: the library's m4aSoundVSyncOn. */
#define m4aSoundVSyncOn GardenSoundVSyncOn
/** Garden_MPlayOpen, 0x0200CD4C: the library's MPlayOpen. */
#define MPlayOpen Garden_MPlayOpen
/** Garden_MPlayStart, 0x0200CDC4: the library's MPlayStart. */
#define MPlayStart Garden_MPlayStart
/** Garden_MPlayStop, 0x0200CEA8: the library's MPlayStop. */
#define MPlayStop Garden_MPlayStop
/** Garden_FadeOutBody, 0x0200CEE8: the library's FadeOutBody. */
#define FadeOutBody Garden_FadeOutBody
/** Garden_TrkVolPitSet, 0x0200CFB0: the library's TrkVolPitSet. */
#define TrkVolPitSet Garden_TrkVolPitSet
/** Garden_MidiKeyToCgbFreq, 0x0200D064: the library's MidiKeyToCgbFreq. */
#define MidiKeyToCgbFreq Garden_MidiKeyToCgbFreq
/** Garden_CgbOscOff, 0x0200D10C: the library's CgbOscOff. */
#define CgbOscOff Garden_CgbOscOff
/** Garden_CgbModVol, 0x0200D15C: the library's CgbModVol. */
#define CgbModVol Garden_CgbModVol
/** Garden_CgbSound, 0x0200D1C4: the library's CgbSound. */
#define CgbSound Garden_CgbSound
/** Garden_m4aMPlayTempoControl, 0x0200D610: the library's m4aMPlayTempoControl. */
#define m4aMPlayTempoControl Garden_m4aMPlayTempoControl
/** Garden_m4aMPlayVolumeControl, 0x0200D638: the library's m4aMPlayVolumeControl. */
#define m4aMPlayVolumeControl Garden_m4aMPlayVolumeControl
/** Garden_m4aMPlayPitchControl, 0x0200D6A0: the library's m4aMPlayPitchControl. */
#define m4aMPlayPitchControl Garden_m4aMPlayPitchControl
/** Garden_m4aMPlayPanpotControl, 0x0200D714: the library's m4aMPlayPanpotControl. */
#define m4aMPlayPanpotControl Garden_m4aMPlayPanpotControl
/** Garden_ClearModM, 0x0200D77C: the library's ClearModM. */
#define ClearModM Garden_ClearModM
/** Garden_m4aMPlayModDepthSet, 0x0200D79C: the library's m4aMPlayModDepthSet. */
#define m4aMPlayModDepthSet Garden_m4aMPlayModDepthSet
/** Garden_m4aMPlayLFOSpeedSet, 0x0200D810: the library's m4aMPlayLFOSpeedSet. */
#define m4aMPlayLFOSpeedSet Garden_m4aMPlayLFOSpeedSet
/** Garden_MP2K_event_memacc, 0x0200D884: the library's MP2K_event_memacc. */
#define MP2K_event_memacc Garden_MP2K_event_memacc
/** Garden_MP2K_event_xcmd, 0x0200D9DC: the library's MP2K_event_xcmd. */
#define MP2K_event_xcmd Garden_MP2K_event_xcmd
/** Garden_MP2K_event_xxx, 0x0200D9FC: the library's MP2K_event_xxx. */
#define MP2K_event_xxx Garden_MP2K_event_xxx
/** Garden_MP2K_event_xwave, 0x0200DA10: the library's MP2K_event_xwave. */
#define MP2K_event_xwave Garden_MP2K_event_xwave
/** Garden_MP2K_event_xtype, 0x0200DA58: the library's MP2K_event_xtype. */
#define MP2K_event_xtype Garden_MP2K_event_xtype
/** Garden_MP2K_event_xatta, 0x0200DA6C: the library's MP2K_event_xatta. */
#define MP2K_event_xatta Garden_MP2K_event_xatta
/** Garden_MP2K_event_xdeca, 0x0200DA80: the library's MP2K_event_xdeca. */
#define MP2K_event_xdeca Garden_MP2K_event_xdeca
/** Garden_MP2K_event_xsust, 0x0200DA94: the library's MP2K_event_xsust. */
#define MP2K_event_xsust Garden_MP2K_event_xsust
/** Garden_MP2K_event_xrele, 0x0200DAA8: the library's MP2K_event_xrele. */
#define MP2K_event_xrele Garden_MP2K_event_xrele
/** Garden_MP2K_event_xiecv, 0x0200DABC: the library's MP2K_event_xiecv. */
#define MP2K_event_xiecv Garden_MP2K_event_xiecv
/** Garden_MP2K_event_xiecl, 0x0200DAC8: the library's MP2K_event_xiecl. */
#define MP2K_event_xiecl Garden_MP2K_event_xiecl
/** Garden_MP2K_event_xleng, 0x0200DAD4: the library's MP2K_event_xleng. */
#define MP2K_event_xleng Garden_MP2K_event_xleng
/** Garden_MP2K_event_xswee, 0x0200DAE8: the library's MP2K_event_xswee. */
#define MP2K_event_xswee Garden_MP2K_event_xswee
/** Garden_MP2K_event_null, 0x0200DAFC: the library's MP2K_event_null. */
#define MP2K_event_null Garden_MP2K_event_null

// what the engine keeps, and its tables
#define gSoundInfo gGardenSoundInfo
#define gMPlayJumpTable gGardenMPlayJumpTable
#define gCgbChans gGardenCgbChans
#define gMPlayMemAccArea gGardenMPlayMemAccArea
#define SoundMainRAM_Buffer gGardenSoundMainRAM_Buffer
#define gMPlayJumpTableTemplate gGardenMPlayJumpTableTemplate
#define gScaleTable gGardenScaleTable
#define gFreqTable gGardenFreqTable
#define gPcmSamplesPerVBlankTable gGardenPcmSamplesPerVBlankTable
#define gCgbScaleTable gGardenCgbScaleTable
#define gCgbFreqTable gGardenCgbFreqTable
#define gNoiseTable gGardenNoiseTable
#define gCgb3Vol gGardenCgb3Vol
#define gClockTable gGardenClockTable
#define gXcmdTable gGardenXcmdTable
#define gMPlayTable gGardenMPlayTable
#define gSongTable gGardenSongTable

#include "garden_calls.h"
#ifdef MATCHING
// what the library's assembly names, which no #define reaches
asm(".set ChnVolSetAsm, Garden_ChnVolSetAsm\n"
    ".set Clear64byte, Garden_Clear64byte\n"
    ".set ClearChain, Garden_ClearChain\n"
    ".set clear_modM, Garden_clear_modM\n"
    ".set FadeOutBody, Garden_FadeOutBody\n"
    ".set ld_r3_tp_adr_i, Garden_ld_r3_tp_adr_i\n"
    ".set ld_r3_tp_adr_i_unchecked, Garden_ld_r3_tp_adr_i_unchecked\n"
    ".set ldrb_r3_r2, Garden_ldrb_r3_r2\n"
    ".set MidiKeyToFreq, Garden_MidiKeyToFreq\n"
    ".set MP2KClearChain, Garden_MP2KClearChain\n"
    ".set MP2K_event_fine, Garden_MP2K_event_fine\n"
    ".set MP2K_event_goto, Garden_MP2K_event_goto\n"
    ".set TrkVolPitSet, Garden_TrkVolPitSet\n"
    ".set gClockTable, gGardenClockTable\n"
    ".set gMPlayJumpTableTemplate, gGardenMPlayJumpTableTemplate\n"
    ".set SoundMainRAM_Buffer, gGardenSoundMainRAM_Buffer\n");
#endif
#include "m4a_internal.h"
// the garden mixes four channels, where the cartridge's game mixes five
#undef DEFAULT_SOUND_MODE
#define DEFAULT_SOUND_MODE (SOUND_MODE_DA_BIT_8 | SOUND_MODE_FREQ_10512 | (15 << SOUND_MODE_MASVOL_SHIFT) | (4 << SOUND_MODE_MAXCHN_SHIFT))

#ifndef MATCHING
#undef UNUSED
#define UNUSED __attribute__((unused))
#endif
#ifdef M4A_TIMED
// the console's time (m4a_console.h), with each function at its place in the program
#undef ADDRESS___divsi3
#define ADDRESS___divsi3 0x0200E70Du
#undef ADDRESS_CpuSet
#define ADDRESS_CpuSet 0x0200DB09u
#undef ADDRESS__call_via_r1
#define ADDRESS__call_via_r1 0x0200E6D5u
// what the engine keeps is in the fast work memory here, and its tables are in the slow one
#undef M4A_EW
#define M4A_EW 0x03000000u
#undef M4A_ROM
#define M4A_ROM 0x02000000u
// the console's own CpuSet (hardware.c) says the way back of the program's
#define GARDEN_SAID(function) (GARDEN_AT(function) == (ADDRESS_CpuSet & ~1u))
#define GARDEN_AT(function) GARDEN_AT_(function)
#define GARDEN_AT_(function) ((uint32_t)ADDRESS_##function & ~1u)
#undef M4A_AT
#define M4A_AT(function, offset) (GARDEN_AT(function) + (offset) + 1u)
#undef M4A_AT_ARM
#define M4A_AT_ARM(function, offset) (GARDEN_AT(function) + (offset))
#undef M4A_TIME
#define M4A_TIME(function, from, to, next, ...)                                                        \
  do {                                                                                                 \
    const uint32_t m4a_at_[] = { 0, ##__VA_ARGS__ };                                                   \
    if (!GARDEN_SAID(function))                                                                        \
      gba_clock_run(GARDEN_AT(function) + (from), GARDEN_AT(function) + (to), (next), m4a_at_ + 1,     \
                    (int)(sizeof m4a_at_ / sizeof m4a_at_[0]) - 1);                                    \
  } while (0)
#undef M4A_TIME_ARM
#define M4A_TIME_ARM(function, from, to, next, ...)                                                    \
  do {                                                                                                 \
    const uint32_t m4a_at_[] = { 0, ##__VA_ARGS__ };                                                   \
    gba_clock_run_arm(GARDEN_AT(function) + (from), GARDEN_AT(function) + (to), (next), m4a_at_ + 1,   \
                      (int)(sizeof m4a_at_ / sizeof m4a_at_[0]) - 1);                                  \
  } while (0)
#undef M4A_TIME_ARM_SKIP
#define M4A_TIME_ARM_SKIP(function, offset) gba_clock_arm_skip(GARDEN_AT(function) + (offset))
#endif

#include "m4a_mixer.c"
#include "m4a_sequencer.c"
#include "m4a_engine.c"
