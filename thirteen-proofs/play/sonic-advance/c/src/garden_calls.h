// What the garden's program was linked with a copy of its own of, for the console's compiler: the console's calls and the
// compiler's helpers. A Dreamport's do the same as the cartridge's, in the time they take from the work memory
// (garden_bios.c).
#ifndef GARDEN_CALLS_H
#define GARDEN_CALLS_H
#ifdef MATCHING
#define ArcTan2 sub_0200DB00
#define CpuFastSet sub_0200DB04
#define CpuSet sub_0200DB08
#define Div sub_0200DB0C
#define Mod sub_0200DB10
#define LZ77UnCompWram sub_0200DB1C
#define Sqrt sub_0200DB24
#define VBlankIntrWait sub_0200DB28
asm(".set _call_via_r0, sub_0200E6D0\n"
    ".set _call_via_r1, sub_0200E6D4\n"
    ".set _call_via_r2, sub_0200E6D8\n"
    ".set _call_via_r3, sub_0200E6DC\n"
    ".set _call_via_r4, sub_0200E6E0\n"
    ".set _call_via_r5, sub_0200E6E4\n"
    ".set _call_via_r6, sub_0200E6E8\n"
    ".set _call_via_r7, sub_0200E6EC\n"
    ".set _call_via_r8, sub_0200E6F0\n"
    ".set _call_via_r9, sub_0200E6F4\n"
    ".set _call_via_sl, sub_0200E6F8\n"
    ".set _call_via_fp, sub_0200E6FC\n"
    ".set _call_via_ip, sub_0200E700\n"
    ".set _call_via_sp, sub_0200E704\n"
    ".set _call_via_lr, sub_0200E708\n"
    ".set __divsi3, sub_0200E70C\n"
    ".set __modsi3, sub_0200E7A4\n");
#else
#define ArcTan2 garden_arctan2
#define Div garden_div
#define Mod garden_mod
#define LZ77UnCompWram garden_lz77_wram
#define Sqrt garden_sqrt
void *memcpy(void *dest, const void *src, unsigned long n);
#endif
#endif
