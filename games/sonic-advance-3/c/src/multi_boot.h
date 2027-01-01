// One cartridge for up to four consoles: the console with it finds the others on the link cable, has each boot what it
// sends, and hears that they run it.
#ifndef MULTI_BOOT_H
#define MULTI_BOOT_H
#include "console.h"

#define NUM_CHILDREN 3

/** What the code keeps, whose first part and pointers the console's BIOS reads as it sends the program. */
struct MultiBoot {
  /* 0x00 */ u32 system_work[5];
  /* 0x14 */ u8 handshake_data;
  /* 0x15 */ u8 padding;
  /* 0x16 */ u16 handshake_timeout;
  /* 0x18 */ u8 probe_count;
  /* 0x19 */ u8 client_data[NUM_CHILDREN];
  /* 0x1C */ u8 palette_data;
  /* 0x1D */ u8 response_bit;
  /* 0x1E */ u8 client_bit;
  /* 0x1F */ u8 reserved1;
  /* 0x20 */ u8 *boot_srcp;
  /* 0x24 */ u8 *boot_endp;
  /* 0x28 */ u8 *masterp;
  /* 0x2C */ u8 *reserved2[NUM_CHILDREN];
  /* 0x38 */ u32 system_work2[4];
  /* 0x48 */ u8 sendflag;
  /* 0x49 */ u8 probe_target_bit;
  /* 0x4A */ u8 check_wait;
  /* 0x4B */ u8 server_type;
};

// what MultiBootMain gives back when it fails
#define ERROR_NO_PROBE_TARGET 0x50
#define ERROR_NO_DLREADY 0x60
#define ERROR_BOOT_FAILURE 0x70
#define ERROR_HANDSHAKE_FAILURE 0x71

extern struct MultiBoot gMultiBootParam;

s32 MultiBootMain(struct MultiBoot *boot);
void MultiBootStartProbe(struct MultiBoot *boot);
void MultiBootStartMaster(struct MultiBoot *boot, const u8 *srcp, s32 length, u8 palette_color, s8 palette_speed);
void MultiBootInit(struct MultiBoot *boot);
s32 MultiBootCheckComplete(struct MultiBoot *boot);

#endif
