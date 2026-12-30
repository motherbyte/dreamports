// Twins of two functions of The Sims's boot program, SLUS_205.73, that give the CRC-32 of a text after raising its
// lower-case letters, one as it reads them and the other with anything outside letters and digits made '_'. Each is
// named by its address in the comment above it, with the table it uses where the console keeps it, as
// games/the-sims/c/proof/addresses/texts-crc-0032AA78.json names it.

typedef unsigned int u32;

extern const u32 table_003A1210[256];

/** 0x0032AA78: the CRC-32 of a text with its lower-case letters raised, a byte at a time by the table at 0x003A1210 */
u32 crc_upper_0032AA78(const char *text) {
  u32 crc = 0xFFFFFFFF;
  while (*text) {
    signed char c = *text;
    if (c >= 'a' && c <= 'z') c -= 32;
    crc = (crc >> 8) ^ table_003A1210[(crc & 0xFF) ^ c];
    text++;
  }
  return ~crc;
}

/** 0x0032AAF0: the CRC-32 of a text with its lower-case letters raised and others outside letters and digits made '_',
 *  a byte at a time by the table at 0x003A1210 */
u32 crc_name_0032AAF0(const char *text) {
  u32 crc = 0xFFFFFFFF;
  while (*text) {
    signed char c = *text;
    if (c >= 'a' && c <= 'z') c -= 32;
    else if (c < 'A' || c > 'Z') {
      if (c < '0' || c > '9') c = '_';
    }
    crc = (crc >> 8) ^ table_003A1210[(crc & 0xFF) ^ c];
    text++;
  }
  return ~crc;
}
