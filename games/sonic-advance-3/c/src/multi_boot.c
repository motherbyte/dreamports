// One cartridge for up to four consoles, as the console's maker gives it to games: each frame the console with the
// cartridge looks for others on the link cable, and once told to, has them boot a program it sends, through the BIOS,
// and checks that each runs it.
#include "multi_boot.h"
#include "multi_sio.h"

s32 MultiBoot(struct MultiBoot *boot);
s32 MultiBootSend(struct MultiBoot *boot, u16 data);
s32 MultiBootHandShake(struct MultiBoot *boot);
void MultiBootWaitSendDone(void);

// what the serial port says, and how fast it goes
#define SIO_MULTI_SI 0x0004
#define SIO_MULTI_SD 0x0008
#define SIO_ID_BITS 0x0030
#define SIO_MULTI_BUSY 0x0080
#define SIO_START 0x0080
#define SIO_115200_BPS 0x0003
// the top byte of what each side sends
#define MASTER_INFO 0x62
#define CLIENT_INFO 0x72
#define MASTER_START_PROBE 0x61
#define MASTER_REQUEST_DLREADY 0x63
#define CLIENT_DLREADY 0x73
#define MASTER_START_DL 0x64
#define SERVER_TYPE_QUICK 1
// in frames
#define CONNECTION_CHECK_WAIT 15
#define HANDSHAKE_TIMEOUT 400
// in bytes
#define SEND_SIZE_MIN 0x100
#define SEND_SIZE_MAX 0x40000

/** What each other console has to say again as it's looked for. */
extern u16 gMultiBootRequiredData[NUM_CHILDREN];

/** Everything from the start: nobody found, and a wait before looking. */
#define BOOT_INIT(boot)                                       \
  (boot)->client_bit = 0;                                     \
  (boot)->probe_count = 0;                                    \
  (boot)->response_bit = 0;                                   \
  (boot)->check_wait = CONNECTION_CHECK_WAIT;                 \
  (boot)->sendflag = 0;                                       \
  (boot)->handshake_timeout = 0;                              \
  REG_WRITE16(REG_RCNT, 0);                                   \
  REG_WRITE16(REG_SIOCNT, SIO_MULTI_MODE | SIO_115200_BPS);   \
  REG_WRITE16(REG_SIOMLT_SEND, 0);

/** MultiBootMain, 0x080C34C8: a frame of it, by the step it is at: the others looked for, the first 192 bytes sent a
 *  halfword at a time, the wait until all are ready, the program sent by the BIOS, and the last check. 0, or what
 *  went wrong. */
s32 MultiBootMain(struct MultiBoot *boot) {
  s32 i, j, k;

  if (MultiBootCheckComplete(boot))
    return 0;
  if (boot->check_wait > CONNECTION_CHECK_WAIT) {
    --boot->check_wait;
    return 0;
  }
output_burst:
  if (boot->sendflag) {
    boot->sendflag = 0;
    i = REG_READ16(REG_SIOCNT) & (SIO_MULTI_BUSY | SIO_ERROR | SIO_ID_BITS | SIO_MULTI_SD | SIO_MULTI_SI);
    if (i != SIO_MULTI_SD) {
      BOOT_INIT(boot);
      return i ^ SIO_MULTI_SD;
    }
  }
  if (boot->probe_count >= 0xe0) {
    i = MultiBootHandShake(boot);
    if (i)
      return i;
    if (boot->server_type == SERVER_TYPE_QUICK && boot->probe_count > 0xe1 && MultiBootCheckComplete(boot) == 0) {
      MultiBootWaitSendDone();
      goto output_burst;
    }
    if (MultiBootCheckComplete(boot) == 0) {
      if (boot->handshake_timeout == 0) {
        BOOT_INIT(boot);
        return ERROR_HANDSHAKE_FAILURE;
      }
      --boot->handshake_timeout;
    }
    return 0;
  }
  switch (boot->probe_count) {
    case 0:
      k = 0x0e;
      for (i = NUM_CHILDREN; i != 0; --i) {
        if (REG_READ16(REG_SIOMULTI0 + i * 2) != 0xffff) {
          break;
        }
        k >>= 1;
      }
      k &= 0x0e;
      boot->response_bit = k;
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        if (boot->client_bit & (1 << i)) {
          if (j != ((CLIENT_INFO << 8) | (1 << i))) {
            k = 0;
            break;
          }
        }
      }
      boot->client_bit &= k;
      if (k == 0)
        boot->check_wait = CONNECTION_CHECK_WAIT;
      if (boot->check_wait) {
        --boot->check_wait;
      } else {
        if (boot->response_bit != boot->client_bit) {
          MultiBootStartProbe(boot);
          goto case_1;
        }
      }
    output_master_info:
      return MultiBootSend(boot, (MASTER_INFO << 8) | boot->client_bit);
    case 1:
    case_1:
      boot->probe_target_bit = 0;
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        if ((j >> 8) == CLIENT_INFO) {
          gMultiBootRequiredData[i - 1] = j;
          j &= 0xff;
          if (j == (1 << i))
            boot->probe_target_bit |= j;
        }
      }
      if (boot->response_bit != boot->probe_target_bit)
        goto output_master_info;
      boot->probe_count = 2;
      return MultiBootSend(boot, (MASTER_START_PROBE << 8) | boot->probe_target_bit);
    case 2:
      for (i = NUM_CHILDREN; i != 0; --i) {
        if (boot->probe_target_bit & (1 << i)) {
          j = REG_READ16(REG_SIOMULTI0 + i * 2);
          if (j != gMultiBootRequiredData[i - 1])
            boot->probe_target_bit ^= 1 << i;
        }
      }
      goto output_header;
    case 0xd0:
      k = 1;
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        boot->client_data[i - 1] = j;
        if (boot->probe_target_bit & (1 << i)) {
          if ((j >> 8) != CLIENT_INFO && (j >> 8) != CLIENT_DLREADY) {
            BOOT_INIT(boot);
            return ERROR_NO_DLREADY;
          }
          if (j == gMultiBootRequiredData[i - 1])
            k = 0;
        }
      }
      if (k == 0)
        return MultiBootSend(boot, (MASTER_REQUEST_DLREADY << 8) | boot->palette_data);
      boot->probe_count = 0xd1;
      k = 0x11;
      for (i = NUM_CHILDREN; i != 0; --i)
        k += boot->client_data[i - 1];
      boot->handshake_data = k;
      return MultiBootSend(boot, (MASTER_START_DL << 8) | (k & 0xff));
    case 0xd1:
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        if (boot->probe_target_bit & (1 << i)) {
          if ((j >> 8) != CLIENT_DLREADY) {
            BOOT_INIT(boot);
            return ERROR_NO_DLREADY;
          }
        }
      }
      i = MultiBoot(boot);
      if (i == 0) {
        boot->probe_count = 0xe0;
        boot->handshake_timeout = HANDSHAKE_TIMEOUT;
        return 0;
      }
      BOOT_INIT(boot);
      boot->check_wait = CONNECTION_CHECK_WAIT * 2;
      return ERROR_BOOT_FAILURE;
    default:
      for (i = NUM_CHILDREN; i != 0; --i) {
        if (boot->probe_target_bit & (1 << i)) {
          j = REG_READ16(REG_SIOMULTI0 + i * 2);
          if ((j >> 8) != (MASTER_START_PROBE + 1 - (boot->probe_count >> 1)) || ((j & 0xff) != (1 << i)))
            boot->probe_target_bit ^= 1 << i;
        }
      }
      if (boot->probe_count == 0xc4) {
        boot->client_bit = boot->probe_target_bit & 0x0e;
        boot->probe_count = 0;
        goto output_master_info;
      }
    output_header:
      if (boot->probe_target_bit == 0) {
        BOOT_INIT(boot);
        return ERROR_NO_PROBE_TARGET;
      }
      boot->probe_count += 2;
      if (boot->probe_count == 0xc4)
        goto output_master_info;
      i = MultiBootSend(boot, (boot->masterp[boot->probe_count - 4 + 1] << 8) | boot->masterp[boot->probe_count - 4]);
      if (i)
        return i;
      if (boot->server_type == SERVER_TYPE_QUICK) {
        MultiBootWaitSendDone();
        goto output_burst;
      }
      return 0;
  }
}

/** MultiBootSend, 0x080C39E4: a halfword sent to the others, unless the cable is busy or not in order, which starts all over. */
s32 MultiBootSend(struct MultiBoot *boot, u16 data) {
  s32 i;

  i = REG_READ16(REG_SIOCNT) & (SIO_MULTI_BUSY | SIO_MULTI_SD | SIO_MULTI_SI);
  if (i != SIO_MULTI_SD) {
    BOOT_INIT(boot);
    return i ^ SIO_MULTI_SD;
  }
  REG_WRITE16(REG_SIOMLT_SEND, data);
  REG_WRITE16(REG_SIOCNT, SIO_MULTI_MODE | SIO_115200_BPS | SIO_START);
  boot->sendflag = 1;
  return 0;
}

/** MultiBootStartProbe, 0x080C3A5C: looks for the others. */
void MultiBootStartProbe(struct MultiBoot *boot) {
  if (boot->probe_count != 0) {
    BOOT_INIT(boot);
    return;
  }
  boot->check_wait = 0;
  boot->client_bit = 0;
  boot->probe_count = 1;
}

/** MultiBootStartMaster, 0x080C3AB0: the program to send, once the others are found, with the colour the sign on their
 *  screens has and how fast it goes. */
void MultiBootStartMaster(struct MultiBoot *boot, const u8 *srcp, s32 length, u8 palette_color, s8 palette_speed) {
  s32 i;

  if (boot->probe_count != 0 || boot->client_bit == 0 || boot->check_wait != 0) {
    BOOT_INIT(boot);
    return;
  }
  boot->boot_srcp = (u8 *)srcp;
  length = (length + 15) & ~15;
  if (length < SEND_SIZE_MIN || length > SEND_SIZE_MAX) {
    BOOT_INIT(boot);
    return;
  }
  boot->boot_endp = (u8 *)(srcp + length);
  switch (palette_speed) {
    case -4:
    case -3:
    case -2:
    case -1:
      i = (palette_color << 3) | (3 - palette_speed);
      break;
    case 0:
      i = 0x38 | palette_color;
      break;
    case 1:
    case 2:
    case 3:
    case 4:
      i = (palette_color << 3) | (palette_speed - 1);
      break;
  }
  boot->palette_data = ((i & 0x3f) << 1) | 0x81;
  boot->probe_count = 0xd0;
}

/** MultiBootHandShake, 0x080C3BF0: the last check: halfwords each console has to give back, then the program's own code. */
s32 MultiBootHandShake(struct MultiBoot *boot) {
  s32 i, j;

#define send_data (boot->system_work[0])
#define must_data (boot->system_work[1])
  switch (boot->probe_count) {
    case 0xe0:
    case_0xe0:
      boot->probe_count = 0xe1;
      must_data = 0x0000;
      send_data = 0x100000;
      return MultiBootSend(boot, 0x0000);
    default:
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        if ((boot->client_bit & (1 << i)) && j != must_data)
          goto case_0xe0;
      }
      ++boot->probe_count;
      must_data = send_data & 0xffff;
      if (send_data == 0x0000) {
        must_data = boot->masterp[0xac] | (boot->masterp[0xad] << 8);
        send_data = must_data << 5;
      }
      send_data >>= 5;
    output_common:
      return MultiBootSend(boot, send_data);
    case 0xe7:
    case 0xe8:
      for (i = NUM_CHILDREN; i != 0; --i) {
        j = REG_READ16(REG_SIOMULTI0 + i * 2);
        if ((boot->client_bit & (1 << i)) && j != must_data) {
          BOOT_INIT(boot);
          return ERROR_HANDSHAKE_FAILURE;
        }
      }
      ++boot->probe_count;
      if (boot->probe_count == 0xe9)
        return 0;
      send_data = boot->masterp[0xae] | (boot->masterp[0xaf] << 8);
      must_data = send_data;
      goto output_common;
  }
#undef send_data
#undef must_data
}

/** MultiBootInit, 0x080C3D0C: everything from the start. */
void MultiBootInit(struct MultiBoot *boot) {
  BOOT_INIT(boot);
}

/** Goes round for so many of the processor's cycles, by how long a round takes where the code is. */
static inline void MultiBootWaitCycles(u32 cycles) {
#ifdef MATCHING
  asm("mov r2, pc\n\t"
      "lsr r2, #24\n\t"
      "mov r1, #12\n\t"
      "cmp r2, #0x02\n\t"
      "beq MultiBootWaitCyclesLoop\n\t"
      "mov r1, #13\n\t"
      "cmp r2, #0x08\n\t"
      "beq MultiBootWaitCyclesLoop\n\t"
      "mov r1, #4\n\t"
      "MultiBootWaitCyclesLoop:\n\t"
      "sub r0, r1\n\t"
      "bgt MultiBootWaitCyclesLoop\n\t" : : : "r0", "r1", "r2");
#else
  (void)cycles;
#endif
}

/** MultiBootCheckComplete, 0x080C3D48: 1 once the others run the program. */
s32 MultiBootCheckComplete(struct MultiBoot *boot) {
  if (boot->probe_count == 0xe9)
    return 1;
  return 0;
}

/** MultiBootWaitSendDone, 0x080C3D5C: waits until a halfword is sent, for a frame at most, and a little more for the others' own
 *  code to take it. */
void MultiBootWaitSendDone(void) {
  s32 i;

  for (i = 0; i < 31069; ++i)
    if ((REG_READ16(REG_SIOCNT) & SIO_START) == 0)
      break;
  MultiBootWaitCycles(600);
}

#ifdef MATCHING
s32 MultiBoot(struct MultiBoot *boot) __attribute__((naked));
#endif

/** MultiBoot, 0x080C71AC: the program sent to the others by the BIOS, which gives back 0 once they all have it. No
 *  console without a cartridge is ever on a Dreamport's cable, so there it says what the BIOS does when nobody takes it. */
s32 MultiBoot(struct MultiBoot *boot) {
#ifdef MATCHING
  asm("mov r1, #1\n\tswi 37\n\tbx lr");
#else
  (void)boot;
  return 1;
#endif
}
