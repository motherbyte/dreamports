// The console's compiler's division of two numbers without a sign, which the name entry's code calls. It's Thumb
// assembly, written here as the routine is, so the console's compiler gives it back byte for byte. In a Dreamport the
// division is C's own.
#include "console.h"

void __div0(void);

#ifdef MATCHING
// its instructions alone, with nothing the compiler adds before or after them
u32 UDiv(u32 numerator, u32 denominator) __attribute__((naked));
#endif

/** UDiv, 0x080999E8: `numerator` divided by `denominator`, both without a sign: the denominator lined up with the
 *  numerator, then what fits taken off a bit at a time, four to a turn. By 0 it calls __div0 and gives back 0. */
u32 UDiv(u32 numerator, u32 denominator) {
#ifdef MATCHING
  asm("cmp r1, #0\n\t"
      "beq .Ludiv_by_0\n\t"
      "mov r3, #1\n\t"
      "mov r2, #0\n\t"
      "push {r4}\n\t"
      "cmp r0, r1\n\t"
      "bcc .Ludiv_got\n\t"
      "mov r4, #1\n\t"
      "lsl r4, r4, #28\n\t"
      ".Ludiv_by_16:\n\t"
      "cmp r1, r4\n\t"
      "bcs .Ludiv_lined_16\n\t"
      "cmp r1, r0\n\t"
      "bcs .Ludiv_lined_16\n\t"
      "lsl r1, r1, #4\n\t"
      "lsl r3, r3, #4\n\t"
      "b .Ludiv_by_16\n\t"
      ".Ludiv_lined_16:\n\t"
      "lsl r4, r4, #3\n\t"
      ".Ludiv_by_2:\n\t"
      "cmp r1, r4\n\t"
      "bcs .Ludiv_turn\n\t"
      "cmp r1, r0\n\t"
      "bcs .Ludiv_turn\n\t"
      "lsl r1, r1, #1\n\t"
      "lsl r3, r3, #1\n\t"
      "b .Ludiv_by_2\n\t"
      ".Ludiv_turn:\n\t"
      "cmp r0, r1\n\t"
      "bcc .Ludiv_bit_1\n\t"
      "sub r0, r0, r1\n\t"
      "orr r2, r3\n\t"
      ".Ludiv_bit_1:\n\t"
      "lsr r4, r1, #1\n\t"
      "cmp r0, r4\n\t"
      "bcc .Ludiv_bit_2\n\t"
      "sub r0, r0, r4\n\t"
      "lsr r4, r3, #1\n\t"
      "orr r2, r4\n\t"
      ".Ludiv_bit_2:\n\t"
      "lsr r4, r1, #2\n\t"
      "cmp r0, r4\n\t"
      "bcc .Ludiv_bit_3\n\t"
      "sub r0, r0, r4\n\t"
      "lsr r4, r3, #2\n\t"
      "orr r2, r4\n\t"
      ".Ludiv_bit_3:\n\t"
      "lsr r4, r1, #3\n\t"
      "cmp r0, r4\n\t"
      "bcc .Ludiv_next\n\t"
      "sub r0, r0, r4\n\t"
      "lsr r4, r3, #3\n\t"
      "orr r2, r4\n\t"
      ".Ludiv_next:\n\t"
      "cmp r0, #0\n\t"
      "beq .Ludiv_got\n\t"
      "lsr r3, r3, #4\n\t"
      "beq .Ludiv_got\n\t"
      "lsr r1, r1, #4\n\t"
      "b .Ludiv_turn\n\t"
      ".Ludiv_got:\n\t"
      "mov r0, r2\n\t"
      "pop {r4}\n\t"
      "mov pc, lr\n\t"
      ".Ludiv_by_0:\n\t"
      "push {lr}\n\t"
      "bl __div0\n\t"
      "mov r0, #0\n\t"
      "pop {pc}");
#else
  if (denominator == 0) {
    __div0();
    return 0;
  }
  return numerator / denominator;
#endif
}
