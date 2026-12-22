// The console's compiler's own helpers, as the Game Boy Advance's compiler links them from its libgcc: the calls it
// makes through a register for a call through a pointer, the division of two numbers with a sign, the remainder of two
// with a sign and of two without one, and the routines that work out sums and comparisons of floats and doubles.
// They're Thumb assembly, written here as the routines are, so the console's compiler gives them back byte for byte,
// which is their proof (match). Each is written by hand from the console's instructions as npm run dp -- read prints them.
//
// In a Dreamport, the C the game is written in does that work itself: a call through a pointer is C's own, and a
// division or a float is the processor's. So a twin's C there is the routine's work, for the function check (twin),
// where one has work it can be checked by. The routines for doubles have the console's stack too, from libgcc_frames.s,
// for a game that calls them by name where the original does and keeps the console's memory.
// each routine is its instructions alone, with nothing the compiler adds before or after them
#ifdef MATCHING
unsigned int _call_via_r0(void) __attribute__((naked));
unsigned int _call_via_r1(void) __attribute__((naked));
unsigned int _call_via_r2(void) __attribute__((naked));
unsigned int _call_via_r3(void) __attribute__((naked));
unsigned int _call_via_r4(void) __attribute__((naked));
unsigned int _call_via_r5(void) __attribute__((naked));
unsigned int _call_via_r6(void) __attribute__((naked));
unsigned int _call_via_r7(void) __attribute__((naked));
unsigned int _call_via_r8(void) __attribute__((naked));
unsigned int _call_via_r9(void) __attribute__((naked));
unsigned int _call_via_sl(void) __attribute__((naked));
unsigned int _call_via_fp(void) __attribute__((naked));
unsigned int _call_via_ip(void) __attribute__((naked));
unsigned int _call_via_sp(void) __attribute__((naked));
unsigned int _call_via_lr(void) __attribute__((naked));
int __divsi3(int numerator, int denominator) __attribute__((naked));
void __div0(void) __attribute__((naked));
int __modsi3(int numerator, int denominator) __attribute__((naked));
unsigned int __umodsi3(unsigned int numerator, unsigned int denominator) __attribute__((naked));
#endif

/** _call_via_r0: a call through r0, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r0(void)
{
#ifdef MATCHING
    asm("bx r0");
#else
    return 0;
#endif
}

/** _call_via_r1: a call through r1, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r1(void)
{
#ifdef MATCHING
    asm("bx r1");
#else
    return 0;
#endif
}

/** _call_via_r2: a call through r2, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r2(void)
{
#ifdef MATCHING
    asm("bx r2");
#else
    return 0;
#endif
}

/** _call_via_r3: a call through r3, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r3(void)
{
#ifdef MATCHING
    asm("bx r3");
#else
    return 0;
#endif
}

/** _call_via_r4: a call through r4, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r4(void)
{
#ifdef MATCHING
    asm("bx r4");
#else
    return 0;
#endif
}

/** _call_via_r5: a call through r5, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r5(void)
{
#ifdef MATCHING
    asm("bx r5");
#else
    return 0;
#endif
}

/** _call_via_r6: a call through r6, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r6(void)
{
#ifdef MATCHING
    asm("bx r6");
#else
    return 0;
#endif
}

/** _call_via_r7: a call through r7, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r7(void)
{
#ifdef MATCHING
    asm("bx r7");
#else
    return 0;
#endif
}

/** _call_via_r8: a call through r8, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r8(void)
{
#ifdef MATCHING
    asm("bx r8");
#else
    return 0;
#endif
}

/** _call_via_r9: a call through r9, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_r9(void)
{
#ifdef MATCHING
    asm("bx r9");
#else
    return 0;
#endif
}

/** _call_via_sl: a call through sl, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_sl(void)
{
#ifdef MATCHING
    asm("bx r10");
#else
    return 0;
#endif
}

/** _call_via_fp: a call through fp, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_fp(void)
{
#ifdef MATCHING
    asm("bx r11");
#else
    return 0;
#endif
}

/** _call_via_ip: a call through ip, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_ip(void)
{
#ifdef MATCHING
    asm("bx r12");
#else
    return 0;
#endif
}

/** _call_via_sp: a call through sp, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_sp(void)
{
#ifdef MATCHING
    asm("bx sp");
#else
    return 0;
#endif
}

/** _call_via_lr: a call through lr, as the compiler makes one through a pointer, which gives back what the
 *  function it calls does. */
unsigned int _call_via_lr(void)
{
#ifdef MATCHING
    asm("bx lr");
#else
    return 0;
#endif
}

void __div0(void);

/**
 * __divsi3: `numerator` divided by `denominator`, rounded toward zero: the two numbers made positive, the quotient
 * a bit at a time, four bits a turn once the denominator is lined up, and its sign as the two numbers' signs say. By 0
 * it calls __div0 and gives back 0, and the lowest number by -1 gives itself.
 */
int __divsi3(int numerator, int denominator)
{
#ifdef MATCHING
    asm("cmp r1, #0\n\t"
        "beq .Ldivsi3_by_0\n\t"
        "push {r4}\n\t"
        "mov r4, r0\n\t"
        "eor r4, r1\n\t"
        "mov r12, r4\n\t"
        "mov r3, #1\n\t"
        "mov r2, #0\n\t"
        "cmp r1, #0\n\t"
        "bpl .Ldivsi3_denominator\n\t"
        "neg r1, r1\n"
        ".Ldivsi3_denominator:\n\t"
        "cmp r0, #0\n\t"
        "bpl .Ldivsi3_numerator\n\t"
        "neg r0, r0\n"
        ".Ldivsi3_numerator:\n\t"
        "cmp r0, r1\n\t"
        "bcc .Ldivsi3_got\n\t"
        "mov r4, #1\n\t"
        "lsl r4, r4, #28\n"
        ".Ldivsi3_by_16:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Ldivsi3_lined_16\n\t"
        "cmp r1, r0\n\t"
        "bcs .Ldivsi3_lined_16\n\t"
        "lsl r1, r1, #4\n\t"
        "lsl r3, r3, #4\n\t"
        "b .Ldivsi3_by_16\n"
        ".Ldivsi3_lined_16:\n\t"
        "lsl r4, r4, #3\n"
        ".Ldivsi3_by_2:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Ldivsi3_turn\n\t"
        "cmp r1, r0\n\t"
        "bcs .Ldivsi3_turn\n\t"
        "lsl r1, r1, #1\n\t"
        "lsl r3, r3, #1\n\t"
        "b .Ldivsi3_by_2\n"
        ".Ldivsi3_turn:\n\t"
        "cmp r0, r1\n\t"
        "bcc .Ldivsi3_bit_1\n\t"
        "sub r0, r0, r1\n\t"
        "orr r2, r3\n"
        ".Ldivsi3_bit_1:\n\t"
        "lsr r4, r1, #1\n\t"
        "cmp r0, r4\n\t"
        "bcc .Ldivsi3_bit_2\n\t"
        "sub r0, r0, r4\n\t"
        "lsr r4, r3, #1\n\t"
        "orr r2, r4\n"
        ".Ldivsi3_bit_2:\n\t"
        "lsr r4, r1, #2\n\t"
        "cmp r0, r4\n\t"
        "bcc .Ldivsi3_bit_3\n\t"
        "sub r0, r0, r4\n\t"
        "lsr r4, r3, #2\n\t"
        "orr r2, r4\n"
        ".Ldivsi3_bit_3:\n\t"
        "lsr r4, r1, #3\n\t"
        "cmp r0, r4\n\t"
        "bcc .Ldivsi3_next\n\t"
        "sub r0, r0, r4\n\t"
        "lsr r4, r3, #3\n\t"
        "orr r2, r4\n"
        ".Ldivsi3_next:\n\t"
        "cmp r0, #0\n\t"
        "beq .Ldivsi3_got\n\t"
        "lsr r3, r3, #4\n\t"
        "beq .Ldivsi3_got\n\t"
        "lsr r1, r1, #4\n\t"
        "b .Ldivsi3_turn\n"
        ".Ldivsi3_got:\n\t"
        "mov r0, r2\n\t"
        "mov r4, r12\n\t"
        "cmp r4, #0\n\t"
        "bpl .Ldivsi3_signed\n\t"
        "neg r0, r0\n"
        ".Ldivsi3_signed:\n\t"
        "pop {r4}\n\t"
        "mov pc, lr\n"
        ".Ldivsi3_by_0:\n\t"
        "push {lr}\n\t"
        "bl __div0\n\t"
        "mov r0, #0\n\t"
        "pop {pc}");
#else
    unsigned n = numerator < 0 ? -(unsigned)numerator : (unsigned)numerator;
    unsigned d = denominator < 0 ? -(unsigned)denominator : (unsigned)denominator;
    unsigned q;
    if (denominator == 0) {
        __div0();
        return 0;
    }
    q = n / d;
    return (int)((numerator ^ denominator) < 0 ? -q : q);
#endif
}

/** __div0: what a division by 0 calls, which does nothing and goes back. */
void __div0(void)
{
#ifdef MATCHING
    asm("mov pc, lr");
#endif
}

/**
 * __modsi3: what is left of `numerator` once divided by `denominator`, with the numerator's sign: the two numbers made
 * positive, the denominator lined up with the numerator, a bit and then four bits at a time, what was taken off too far
 * added back at the end, and the remainder made negative when the numerator was. By 0 it calls __div0 and gives back 0.
 */
int __modsi3(int numerator, int denominator)
{
#ifdef MATCHING
    asm("mov r3, #1\n\t"
        "cmp r1, #0\n\t"
        "beq .Lmodsi3_by_0\n\t"
        "bpl .Lmodsi3_denominator\n\t"
        "neg r1, r1\n"
        ".Lmodsi3_denominator:\n\t"
        "push {r4}\n\t"
        "push {r0}\n\t"
        "cmp r0, #0\n\t"
        "bpl .Lmodsi3_numerator\n\t"
        "neg r0, r0\n"
        ".Lmodsi3_numerator:\n\t"
        "cmp r0, r1\n\t"
        "bcc .Lmodsi3_got\n\t"
        "mov r4, #1\n\t"
        "lsl r4, r4, #28\n"
        ".Lmodsi3_by_16:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Lmodsi3_lined_16\n\t"
        "cmp r1, r0\n\t"
        "bcs .Lmodsi3_lined_16\n\t"
        "lsl r1, r1, #4\n\t"
        "lsl r3, r3, #4\n\t"
        "b .Lmodsi3_by_16\n"
        ".Lmodsi3_lined_16:\n\t"
        "lsl r4, r4, #3\n"
        ".Lmodsi3_by_2:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Lmodsi3_turn\n\t"
        "cmp r1, r0\n\t"
        "bcs .Lmodsi3_turn\n\t"
        "lsl r1, r1, #1\n\t"
        "lsl r3, r3, #1\n\t"
        "b .Lmodsi3_by_2\n"
        ".Lmodsi3_turn:\n\t"
        "mov r2, #0\n\t"
        "cmp r0, r1\n\t"
        "bcc .Lmodsi3_bit_1\n\t"
        "sub r0, r0, r1\n"
        ".Lmodsi3_bit_1:\n\t"
        "lsr r4, r1, #1\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lmodsi3_bit_2\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #1\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n"
        ".Lmodsi3_bit_2:\n\t"
        "lsr r4, r1, #2\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lmodsi3_bit_3\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #2\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n"
        ".Lmodsi3_bit_3:\n\t"
        "lsr r4, r1, #3\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lmodsi3_next\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #3\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n"
        ".Lmodsi3_next:\n\t"
        "mov r12, r3\n\t"
        "cmp r0, #0\n\t"
        "beq .Lmodsi3_add_back\n\t"
        "lsr r3, r3, #4\n\t"
        "beq .Lmodsi3_add_back\n\t"
        "lsr r1, r1, #4\n\t"
        "b .Lmodsi3_turn\n"
        ".Lmodsi3_add_back:\n\t"
        "mov r4, #14\n\t"
        "lsl r4, r4, #28\n\t"
        "and r2, r4\n\t"
        "beq .Lmodsi3_got\n\t"
        "mov r3, r12\n\t"
        "mov r4, #3\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lmodsi3_add_2\n\t"
        "lsr r4, r1, #3\n\t"
        "add r0, r0, r4\n"
        ".Lmodsi3_add_2:\n\t"
        "mov r3, r12\n\t"
        "mov r4, #2\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lmodsi3_add_1\n\t"
        "lsr r4, r1, #2\n\t"
        "add r0, r0, r4\n"
        ".Lmodsi3_add_1:\n\t"
        "mov r3, r12\n\t"
        "mov r4, #1\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lmodsi3_got\n\t"
        "lsr r4, r1, #1\n\t"
        "add r0, r0, r4\n"
        ".Lmodsi3_got:\n\t"
        "pop {r4}\n\t"
        "cmp r4, #0\n\t"
        "bpl .Lmodsi3_signed\n\t"
        "neg r0, r0\n"
        ".Lmodsi3_signed:\n\t"
        "pop {r4}\n\t"
        "mov pc, lr\n"
        ".Lmodsi3_by_0:\n\t"
        "push {lr}\n\t"
        "bl __div0\n\t"
        "mov r0, #0\n\t"
        "pop {pc}");
#else
    unsigned n = numerator < 0 ? -(unsigned)numerator : (unsigned)numerator;
    unsigned d = denominator < 0 ? -(unsigned)denominator : (unsigned)denominator;
    unsigned r;
    if (denominator == 0) {
        __div0();
        return 0;
    }
    r = n % d;
    return (int)(numerator < 0 ? -r : r);
#endif
}

/**
 * __umodsi3: what is left of `numerator` once divided by `denominator`, both without a sign: the denominator lined up
 * with the numerator, a bit and then four bits at a time, and what was taken off too far added back at the end. By 0
 * it calls __div0 and gives back 0.
 */
unsigned int __umodsi3(unsigned int numerator, unsigned int denominator)
{
#ifdef MATCHING
    asm(
        "cmp r1, #0\n\t"
        "beq .Lumodsi3_b6\n\t"
        "mov r3, #1\n\t"
        "cmp r0, r1\n\t"
        "bcs .Lumodsi3_c\n\t"
        "mov pc, lr\n\t"
        ".Lumodsi3_c:\n\t"
        "push {r4}\n\t"
        "mov r4, #1\n\t"
        "lsl r4, r4, #28\n\t"
        ".Lumodsi3_12:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Lumodsi3_20\n\t"
        "cmp r1, r0\n\t"
        "bcs .Lumodsi3_20\n\t"
        "lsl r1, r1, #4\n\t"
        "lsl r3, r3, #4\n\t"
        "b .Lumodsi3_12\n\t"
        ".Lumodsi3_20:\n\t"
        "lsl r4, r4, #3\n\t"
        ".Lumodsi3_22:\n\t"
        "cmp r1, r4\n\t"
        "bcs .Lumodsi3_30\n\t"
        "cmp r1, r0\n\t"
        "bcs .Lumodsi3_30\n\t"
        "lsl r1, r1, #1\n\t"
        "lsl r3, r3, #1\n\t"
        "b .Lumodsi3_22\n\t"
        ".Lumodsi3_30:\n\t"
        "mov r2, #0\n\t"
        "cmp r0, r1\n\t"
        "bcc .Lumodsi3_38\n\t"
        "sub r0, r0, r1\n\t"
        ".Lumodsi3_38:\n\t"
        "lsr r4, r1, #1\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lumodsi3_4a\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #1\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n\t"
        ".Lumodsi3_4a:\n\t"
        "lsr r4, r1, #2\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lumodsi3_5c\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #2\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n\t"
        ".Lumodsi3_5c:\n\t"
        "lsr r4, r1, #3\n\t"
        "cmp r0, r4\n\t"
        "bcc .Lumodsi3_6e\n\t"
        "sub r0, r0, r4\n\t"
        "mov r12, r3\n\t"
        "mov r4, #3\n\t"
        "ror r3, r4\n\t"
        "orr r2, r3\n\t"
        "mov r3, r12\n\t"
        ".Lumodsi3_6e:\n\t"
        "mov r12, r3\n\t"
        "cmp r0, #0\n\t"
        "beq .Lumodsi3_7c\n\t"
        "lsr r3, r3, #4\n\t"
        "beq .Lumodsi3_7c\n\t"
        "lsr r1, r1, #4\n\t"
        "b .Lumodsi3_30\n\t"
        ".Lumodsi3_7c:\n\t"
        "mov r4, #14\n\t"
        "lsl r4, r4, #28\n\t"
        "and r2, r4\n\t"
        "bne .Lumodsi3_88\n\t"
        "pop {r4}\n\t"
        "mov pc, lr\n\t"
        ".Lumodsi3_88:\n\t"
        "mov r3, r12\n\t"
        "mov r4, #3\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lumodsi3_96\n\t"
        "lsr r4, r1, #3\n\t"
        "add r0, r0, r4\n\t"
        ".Lumodsi3_96:\n\t"
        "mov r3, r12\n\t"
        "mov r4, #2\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lumodsi3_a4\n\t"
        "lsr r4, r1, #2\n\t"
        "add r0, r0, r4\n\t"
        ".Lumodsi3_a4:\n\t"
        "mov r3, r12\n\t"
        "mov r4, #1\n\t"
        "ror r3, r4\n\t"
        "tst r2, r3\n\t"
        "beq .Lumodsi3_b2\n\t"
        "lsr r4, r1, #1\n\t"
        "add r0, r0, r4\n\t"
        ".Lumodsi3_b2:\n\t"
        "pop {r4}\n\t"
        "mov pc, lr\n\t"
        ".Lumodsi3_b6:\n\t"
        "push {lr}\n\t"
        "bl __div0\n\t"
        "mov r0, #0\n\t"
        "pop {pc}");
#else
    if (denominator == 0) {
        __div0();
        return 0;
    }
    return numerator % denominator;
#endif
}

// The compiler's decimal numbers. The console has no hardware for them, so the compiler calls these routines for every
// sum or comparison of a float or a double. Each takes a number apart into its kind, its sign, its power of two and its
// digits, works on those and puts the number back together. A double comes in two registers, its high word first.

/** What kind of number a decimal one taken apart is. */
enum { KIT_FP_SIGNALING_NAN, KIT_FP_QUIET_NAN, KIT_FP_ZERO, KIT_FP_NUMBER, KIT_FP_INFINITY };

/** A double taken apart: its kind, its sign, its power of two, and its 53 digits with the top one at bit 60 and 8 bits
 *  under the last kept for rounding, low word first. */
struct kit_double_parts {
    unsigned int kind;
    unsigned int sign;
    int exp;
    unsigned int fraction[2];
};

/** A float taken apart: its kind, its sign, its power of two, and its 24 digits with the top one at bit 30 and 7 bits
 *  under the last kept for rounding. */
struct kit_float_parts {
    unsigned int kind;
    unsigned int sign;
    int exp;
    unsigned int fraction;
};

#ifdef MATCHING
unsigned long long __pack_d(const struct kit_double_parts *parts) __attribute__((naked));
void __unpack_d(const unsigned int *words, struct kit_double_parts *parts) __attribute__((naked));
int __fpcmp_parts_d(const struct kit_double_parts *a, const struct kit_double_parts *b) __attribute__((naked));
int __gtdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow) __attribute__((naked));
unsigned long long __floatsidf(int value) __attribute__((naked));
unsigned long long __muldf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow) __attribute__((naked));
int __fixdfsi(unsigned int high, unsigned int low) __attribute__((naked));
unsigned long long __lshrdi3(unsigned int low, unsigned int high, int shift) __attribute__((naked));
unsigned long long __muldi3(unsigned int aLow, unsigned int aHigh, unsigned int bLow, unsigned int bHigh) __attribute__((naked));
unsigned int __pack_f(const struct kit_float_parts *parts) __attribute__((naked));
void __unpack_f(const unsigned int *word, struct kit_float_parts *parts) __attribute__((naked));
struct kit_float_parts *_fpadd_parts_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                       struct kit_float_parts *sum) __attribute__((naked));
unsigned int __subsf3(unsigned int a, unsigned int b) __attribute__((naked));
unsigned int __floatsisf(int value) __attribute__((naked));
int __fixsfsi(unsigned int value) __attribute__((naked));
#else
unsigned long long __pack_d(const struct kit_double_parts *parts);
void __unpack_d(const unsigned int *words, struct kit_double_parts *parts);
int __fpcmp_parts_d(const struct kit_double_parts *a, const struct kit_double_parts *b);
unsigned long long __lshrdi3(unsigned int low, unsigned int high, int shift);
unsigned long long __muldi3(unsigned int aLow, unsigned int aHigh, unsigned int bLow, unsigned int bHigh);
unsigned int __pack_f(const struct kit_float_parts *parts);
void __unpack_f(const unsigned int *word, struct kit_float_parts *parts);
struct kit_float_parts *_fpadd_parts_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                       struct kit_float_parts *sum);
#endif

/** The double that isn't a number, as an infinity times zero gives: the game keeps it in its own memory. */
extern const struct kit_double_parts __thenan_df;
/** The number that isn't one, as a sum of two infinities of opposite signs gives: the game keeps it in its own memory. */
extern const struct kit_float_parts __thenan_sf;

/**
 * __pack_d: a double put back together from its parts, given back as the console's compiler gives one, its high word in
 * the first register: the digits rounded to the nearest, a tie to the even one, and moved up a power where rounding
 * carried. A power too small leaves the number's digits shifted down with no rounding, one too large an infinity.
 */
unsigned long long __pack_d(const struct kit_double_parts *parts)
{
#ifdef MATCHING
    asm(
        "push {r4-r7, lr}\n\t"
        "sub sp, #8\n\t"
        "mov r1, r0\n\t"
        "ldr r4, [r1, #12]\n\t"
        "ldr r5, [r1, #16]\n\t"
        "ldr r7, [r1, #4]\n\t"
        "mov r6, #0\n\t"
        "mov r2, #0\n\t"
        "ldr r0, [r1, #0]\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lpack_d_18\n\t"
        "mov r2, #1\n\t"
        ".Lpack_d_18:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lpack_d_38\n\t"
        "ldr r6, .Lpack_d_2c\n\t"
        "ldr r2, .Lpack_d_30\n\t"
        "ldr r3, .Lpack_d_34\n\t"
        "mov r0, r4\n\t"
        "mov r1, r5\n\t"
        "orr r1, r3\n\t"
        "b .Lpack_d_f0\n\t"
        ".hword 0x0000\n\t"
        ".Lpack_d_2c:\n\t"
        ".word 0x000007FF\n\t"
        ".Lpack_d_30:\n\t"
        ".word 0x00000000\n\t"
        ".Lpack_d_34:\n\t"
        ".word 0x00080000\n\t"
        ".Lpack_d_38:\n\t"
        "mov r2, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lpack_d_40\n\t"
        "mov r2, #1\n\t"
        ".Lpack_d_40:\n\t"
        "cmp r2, #0\n\t"
        "bne .Lpack_d_8c\n\t"
        "mov r2, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lpack_d_4c\n\t"
        "mov r2, #1\n\t"
        ".Lpack_d_4c:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lpack_d_56\n\t"
        "mov r4, #0\n\t"
        "mov r5, #0\n\t"
        "b .Lpack_d_f4\n\t"
        ".Lpack_d_56:\n\t"
        "mov r0, r5\n\t"
        "orr r0, r4\n\t"
        "cmp r0, #0\n\t"
        "beq .Lpack_d_f4\n\t"
        "ldr r2, [r1, #8]\n\t"
        "ldr r0, .Lpack_d_74\n\t"
        "cmp r2, r0\n\t"
        "bge .Lpack_d_86\n\t"
        "sub r2, r0, r2\n\t"
        "cmp r2, #56\n\t"
        "ble .Lpack_d_78\n\t"
        "mov r4, #0\n\t"
        "mov r5, #0\n\t"
        "b .Lpack_d_e6\n\t"
        ".hword 0x0000\n\t"
        ".Lpack_d_74:\n\t"
        ".word 0xFFFFFC02\n\t"
        ".Lpack_d_78:\n\t"
        "mov r1, r5\n\t"
        "mov r0, r4\n\t"
        "bl __lshrdi3\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "b .Lpack_d_e6\n\t"
        ".Lpack_d_86:\n\t"
        "ldr r0, .Lpack_d_94\n\t"
        "cmp r2, r0\n\t"
        "ble .Lpack_d_9c\n\t"
        ".Lpack_d_8c:\n\t"
        "ldr r6, .Lpack_d_98\n\t"
        "mov r4, #0\n\t"
        "mov r5, #0\n\t"
        "b .Lpack_d_f4\n\t"
        ".Lpack_d_94:\n\t"
        ".word 0x000003FF\n\t"
        ".Lpack_d_98:\n\t"
        ".word 0x000007FF\n\t"
        ".Lpack_d_9c:\n\t"
        "ldr r0, .Lpack_d_c4\n\t"
        "add r6, r2, r0\n\t"
        "mov r0, #255\n\t"
        "mov r1, r4\n\t"
        "and r1, r0\n\t"
        "mov r2, #0\n\t"
        "cmp r1, #128\n\t"
        "bne .Lpack_d_c8\n\t"
        "cmp r2, #0\n\t"
        "bne .Lpack_d_c8\n\t"
        "add r0, #1\n\t"
        "mov r1, r4\n\t"
        "and r1, r0\n\t"
        "mov r0, r2\n\t"
        "orr r0, r1\n\t"
        "cmp r0, #0\n\t"
        "beq .Lpack_d_d0\n\t"
        "mov r0, #128\n\t"
        "mov r1, #0\n\t"
        "b .Lpack_d_cc\n\t"
        ".Lpack_d_c4:\n\t"
        ".word 0x000003FF\n\t"
        ".Lpack_d_c8:\n\t"
        "mov r0, #127\n\t"
        "mov r1, #0\n\t"
        ".Lpack_d_cc:\n\t"
        "add r4, r4, r0\n\t"
        "adc r5, r1\n\t"
        ".Lpack_d_d0:\n\t"
        "ldr r0, .Lpack_d_134\n\t"
        "cmp r5, r0\n\t"
        "bls .Lpack_d_e6\n\t"
        "lsl r3, r5, #31\n\t"
        "lsr r2, r4, #1\n\t"
        "mov r0, r3\n\t"
        "orr r0, r2\n\t"
        "lsr r1, r5, #1\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "add r6, #1\n\t"
        ".Lpack_d_e6:\n\t"
        "lsl r3, r5, #24\n\t"
        "lsr r2, r4, #8\n\t"
        "mov r0, r3\n\t"
        "orr r0, r2\n\t"
        "lsr r1, r5, #8\n\t"
        ".Lpack_d_f0:\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        ".Lpack_d_f4:\n\t"
        "str r4, [sp, #0]\n\t"
        "ldr r2, .Lpack_d_138\n\t"
        "and r2, r5\n\t"
        "ldr r0, [sp, #4]\n\t"
        "ldr r1, .Lpack_d_13c\n\t"
        "and r0, r1\n\t"
        "orr r0, r2\n\t"
        "str r0, [sp, #4]\n\t"
        "mov r2, sp\n\t"
        "ldr r1, .Lpack_d_140\n\t"
        "mov r0, r1\n\t"
        "and r6, r0\n\t"
        "lsl r1, r6, #4\n\t"
        "ldr r0, .Lpack_d_144\n\t"
        "ldrh r3, [r2, #6]\n\t"
        "and r0, r3\n\t"
        "orr r0, r1\n\t"
        "strh r0, [r2, #6]\n\t"
        "lsl r1, r7, #7\n\t"
        "mov r0, #127\n\t"
        "ldrb r3, [r2, #7]\n\t"
        "and r0, r3\n\t"
        "orr r0, r1\n\t"
        "strb r0, [r2, #7]\n\t"
        "ldr r1, [sp, #0]\n\t"
        "ldr r0, [sp, #4]\n\t"
        "str r0, [sp, #0]\n\t"
        "str r1, [sp, #4]\n\t"
        "ldr r0, [sp, #0]\n\t"
        "ldr r1, [sp, #4]\n\t"
        "add sp, #8\n\t"
        "pop {r4-r7, pc}\n\t"
        ".Lpack_d_134:\n\t"
        ".word 0x1FFFFFFF\n\t"
        ".Lpack_d_138:\n\t"
        ".word 0x000FFFFF\n\t"
        ".Lpack_d_13c:\n\t"
        ".word 0xFFF00000\n\t"
        ".Lpack_d_140:\n\t"
        ".word 0x000007FF\n\t"
        ".Lpack_d_144:\n\t"
        ".word 0xFFFF800F");
#else
    unsigned long long fraction = (unsigned long long)parts->fraction[1] << 32 | parts->fraction[0];
    unsigned int exp = 0, high;

    if (parts->kind <= KIT_FP_QUIET_NAN) {
        exp = 0x7FF;
        fraction |= 1ull << 51;
    } else if (parts->kind == KIT_FP_INFINITY) {
        exp = 0x7FF;
        fraction = 0;
    } else if (parts->kind == KIT_FP_ZERO) {
        fraction = 0;
    } else if (fraction != 0) {
        if (parts->exp < -1022) {
            int shift = -1022 - parts->exp;
            fraction = shift > 56 ? 0 : __lshrdi3((unsigned int)fraction, (unsigned int)(fraction >> 32), shift);
            fraction >>= 8;
        } else if (parts->exp > 1023) {
            exp = 0x7FF;
            fraction = 0;
        } else {
            exp = parts->exp + 1023;
            if ((fraction & 0xFF) == 0x80) {
                if (fraction & 0x100) {
                    fraction += 0x80;
                }
            } else {
                fraction += 0x7F;
            }
            if ((unsigned int)(fraction >> 32) > 0x1FFFFFFF) {
                fraction >>= 1;
                exp++;
            }
            fraction >>= 8;
        }
    }
    high = ((unsigned int)(fraction >> 32) & 0xFFFFF) | (exp & 0x7FF) << 20 | parts->sign << 31;
    return (unsigned long long)(unsigned int)fraction << 32 | high;
#endif
}

/**
 * __unpack_d: the double in `words`, its high word first, taken apart into `parts`: a number too small for its power has
 * its digits moved up to the top and its power taken down with them. A zero or an infinity is given only its kind and
 * sign, and a number that isn't one keeps its digits as they were.
 */
void __unpack_d(const unsigned int *words, struct kit_double_parts *parts)
{
#ifdef MATCHING
    asm(
        "push {r4-r7, lr}\n\t"
        "sub sp, #8\n\t"
        "mov r2, r0\n\t"
        "mov r6, r1\n\t"
        "ldr r1, [r2, #4]\n\t"
        "str r1, [sp, #0]\n\t"
        "ldr r0, [r2, #0]\n\t"
        "str r0, [sp, #4]\n\t"
        "mov r2, sp\n\t"
        "mov r4, r1\n\t"
        "lsl r0, r0, #12\n\t"
        "lsr r5, r0, #12\n\t"
        "ldrh r3, [r2, #6]\n\t"
        "lsl r0, r3, #17\n\t"
        "lsr r3, r0, #21\n\t"
        "ldrb r2, [r2, #7]\n\t"
        "lsr r0, r2, #7\n\t"
        "str r0, [r6, #4]\n\t"
        "cmp r3, #0\n\t"
        "bne .Lunpack_d_74\n\t"
        "orr r1, r5\n\t"
        "cmp r1, #0\n\t"
        "bne .Lunpack_d_34\n\t"
        "mov r0, #2\n\t"
        "str r0, [r6, #0]\n\t"
        "b .Lunpack_d_c8\n\t"
        ".Lunpack_d_34:\n\t"
        "ldr r0, .Lunpack_d_6c\n\t"
        "str r0, [r6, #8]\n\t"
        "lsr r3, r4, #24\n\t"
        "lsl r2, r5, #8\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r4, #8\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "mov r0, #3\n\t"
        "str r0, [r6, #0]\n\t"
        "ldr r0, .Lunpack_d_70\n\t"
        "cmp r5, r0\n\t"
        "bhi .Lunpack_d_a4\n\t"
        "mov r7, r0\n\t"
        ".Lunpack_d_52:\n\t"
        "lsr r3, r4, #31\n\t"
        "lsl r2, r5, #1\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r4, #1\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "ldr r0, [r6, #8]\n\t"
        "sub r0, #1\n\t"
        "str r0, [r6, #8]\n\t"
        "cmp r5, r7\n\t"
        "bls .Lunpack_d_52\n\t"
        "b .Lunpack_d_a4\n\t"
        ".Lunpack_d_6c:\n\t"
        ".word 0xFFFFFC02\n\t"
        ".Lunpack_d_70:\n\t"
        ".word 0x0FFFFFFF\n\t"
        ".Lunpack_d_74:\n\t"
        "ldr r0, .Lunpack_d_88\n\t"
        "cmp r3, r0\n\t"
        "bne .Lunpack_d_aa\n\t"
        "orr r1, r5\n\t"
        "cmp r1, #0\n\t"
        "bne .Lunpack_d_8c\n\t"
        "mov r0, #4\n\t"
        "str r0, [r6, #0]\n\t"
        "b .Lunpack_d_c8\n\t"
        ".hword 0x0000\n\t"
        ".Lunpack_d_88:\n\t"
        ".word 0x000007FF\n\t"
        ".Lunpack_d_8c:\n\t"
        "mov r2, #128\n\t"
        "lsl r2, r2, #12\n\t"
        "mov r0, #0\n\t"
        "mov r1, r5\n\t"
        "and r1, r2\n\t"
        "orr r1, r0\n\t"
        "cmp r1, #0\n\t"
        "beq .Lunpack_d_a2\n\t"
        "mov r0, #1\n\t"
        "str r0, [r6, #0]\n\t"
        "b .Lunpack_d_a4\n\t"
        ".Lunpack_d_a2:\n\t"
        "str r1, [r6, #0]\n\t"
        ".Lunpack_d_a4:\n\t"
        "str r4, [r6, #12]\n\t"
        "str r5, [r6, #16]\n\t"
        "b .Lunpack_d_c8\n\t"
        ".Lunpack_d_aa:\n\t"
        "ldr r1, .Lunpack_d_cc\n\t"
        "add r0, r3, r1\n\t"
        "str r0, [r6, #8]\n\t"
        "mov r0, #3\n\t"
        "str r0, [r6, #0]\n\t"
        "lsr r3, r4, #24\n\t"
        "lsl r2, r5, #8\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r4, #8\n\t"
        "ldr r2, .Lunpack_d_d0\n\t"
        "ldr r3, .Lunpack_d_d4\n\t"
        "orr r1, r3\n\t"
        "str r0, [r6, #12]\n\t"
        "str r1, [r6, #16]\n\t"
        ".Lunpack_d_c8:\n\t"
        "add sp, #8\n\t"
        "pop {r4-r7, pc}\n\t"
        ".Lunpack_d_cc:\n\t"
        ".word 0xFFFFFC01\n\t"
        ".Lunpack_d_d0:\n\t"
        ".word 0x00000000\n\t"
        ".Lunpack_d_d4:\n\t"
        ".word 0x10000000");
#else
    unsigned int high = words[0], low = words[1];
    unsigned long long fraction = (unsigned long long)(high & 0xFFFFF) << 32 | low;
    unsigned int exp = high >> 20 & 0x7FF;

    parts->sign = high >> 31;
    if (exp == 0) {
        if (fraction == 0) {
            parts->kind = KIT_FP_ZERO;
            return;
        }
        parts->exp = -1022;
        fraction <<= 8;
        parts->kind = KIT_FP_NUMBER;
        while ((unsigned int)(fraction >> 32) <= 0x0FFFFFFF) {
            fraction <<= 1;
            parts->exp--;
        }
    } else if (exp == 0x7FF) {
        if (fraction == 0) {
            parts->kind = KIT_FP_INFINITY;
            return;
        }
        parts->kind = fraction & 1ull << 51 ? KIT_FP_QUIET_NAN : KIT_FP_SIGNALING_NAN;
    } else {
        parts->exp = exp - 1023;
        parts->kind = KIT_FP_NUMBER;
        fraction = fraction << 8 | 1ull << 60;
    }
    parts->fraction[0] = (unsigned int)fraction;
    parts->fraction[1] = (unsigned int)(fraction >> 32);
#endif
}

/**
 * __muldf3: a double times another, each given in two words, the high one first, as __floatsidf gives one: their digits
 * multiplied in full, the product moved to have its top digit at bit 60, and a tie rounded up when its last digit is odd
 * or anything is left under it. An infinity times zero gives the number that isn't one.
 */
unsigned long long __muldf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
#ifdef MATCHING
    asm(
        "push {r4-r7, lr}\n\t"
        "mov r7, r10\n\t"
        "mov r6, r9\n\t"
        "mov r5, r8\n\t"
        "push {r5-r7}\n\t"
        "sub sp, #116\n\t"
        "str r0, [sp, #60]\n\t"
        "str r1, [sp, #64]\n\t"
        "str r2, [sp, #68]\n\t"
        "str r3, [sp, #72]\n\t"
        "add r0, sp, #60\n\t"
        "mov r1, sp\n\t"
        "bl __unpack_d\n\t"
        "add r0, sp, #68\n\t"
        "add r4, sp, #20\n\t"
        "mov r1, r4\n\t"
        "bl __unpack_d\n\t"
        "mov r8, sp\n\t"
        "add r0, sp, #40\n\t"
        "mov r10, r0\n\t"
        "mov r0, #0\n\t"
        "ldr r1, [sp, #0]\n\t"
        "cmp r1, #1\n\t"
        "bhi .Lmuldf3_36\n\t"
        "mov r0, #1\n\t"
        ".Lmuldf3_36:\n\t"
        "cmp r0, #0\n\t"
        "bne .Lmuldf3_9a\n\t"
        "mov r2, #0\n\t"
        "ldr r0, [sp, #20]\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lmuldf3_44\n\t"
        "mov r2, #1\n\t"
        ".Lmuldf3_44:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lmuldf3_4c\n\t"
        "ldr r0, [sp, #4]\n\t"
        "b .Lmuldf3_bc\n\t"
        ".Lmuldf3_4c:\n\t"
        "mov r2, #0\n\t"
        "cmp r1, #4\n\t"
        "bne .Lmuldf3_54\n\t"
        "mov r2, #1\n\t"
        ".Lmuldf3_54:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lmuldf3_66\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lmuldf3_60\n\t"
        "mov r1, #1\n\t"
        ".Lmuldf3_60:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lmuldf3_7e\n\t"
        "b .Lmuldf3_9a\n\t"
        ".Lmuldf3_66:\n\t"
        "mov r2, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lmuldf3_6e\n\t"
        "mov r2, #1\n\t"
        ".Lmuldf3_6e:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lmuldf3_8e\n\t"
        "mov r0, #0\n\t"
        "cmp r1, #2\n\t"
        "bne .Lmuldf3_7a\n\t"
        "mov r0, #1\n\t"
        ".Lmuldf3_7a:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lmuldf3_88\n\t"
        ".Lmuldf3_7e:\n\t"
        "ldr r0, .Lmuldf3_84\n\t"
        "b .Lmuldf3_286\n\t"
        ".hword 0x0000\n\t"
        ".Lmuldf3_84:\n\t"
        ".word __thenan_df\n\t"
        ".Lmuldf3_88:\n\t"
        "mov r1, r8\n\t"
        "ldr r0, [r1, #4]\n\t"
        "b .Lmuldf3_bc\n\t"
        ".Lmuldf3_8e:\n\t"
        "mov r2, #0\n\t"
        "cmp r1, #2\n\t"
        "bne .Lmuldf3_96\n\t"
        "mov r2, #1\n\t"
        ".Lmuldf3_96:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lmuldf3_ac\n\t"
        ".Lmuldf3_9a:\n\t"
        "ldr r0, [sp, #4]\n\t"
        "ldr r1, [sp, #24]\n\t"
        "eor r0, r1\n\t"
        "neg r1, r0\n\t"
        "orr r1, r0\n\t"
        "lsr r1, r1, #31\n\t"
        "str r1, [sp, #4]\n\t"
        "mov r0, sp\n\t"
        "b .Lmuldf3_286\n\t"
        ".Lmuldf3_ac:\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lmuldf3_b4\n\t"
        "mov r1, #1\n\t"
        ".Lmuldf3_b4:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lmuldf3_cc\n\t"
        "mov r2, r8\n\t"
        "ldr r0, [r2, #4]\n\t"
        ".Lmuldf3_bc:\n\t"
        "ldr r1, [sp, #24]\n\t"
        "eor r0, r1\n\t"
        "neg r1, r0\n\t"
        "orr r1, r0\n\t"
        "lsr r1, r1, #31\n\t"
        "str r1, [sp, #24]\n\t"
        "mov r0, r4\n\t"
        "b .Lmuldf3_286\n\t"
        ".Lmuldf3_cc:\n\t"
        "mov r4, r8\n\t"
        "ldr r0, [r4, #12]\n\t"
        "ldr r1, [r4, #16]\n\t"
        "mov r6, r0\n\t"
        "mov r7, #0\n\t"
        "str r1, [sp, #76]\n\t"
        "mov r5, #0\n\t"
        "str r5, [sp, #80]\n\t"
        "ldr r0, [sp, #32]\n\t"
        "ldr r1, [sp, #36]\n\t"
        "mov r4, r0\n\t"
        "str r1, [sp, #84]\n\t"
        "mov r0, #0\n\t"
        "str r0, [sp, #88]\n\t"
        "mov r1, r5\n\t"
        "mov r0, r4\n\t"
        "mov r3, r7\n\t"
        "mov r2, r6\n\t"
        "bl __muldi3\n\t"
        "str r0, [sp, #92]\n\t"
        "str r1, [sp, #96]\n\t"
        "ldr r0, [sp, #84]\n\t"
        "ldr r1, [sp, #88]\n\t"
        "mov r3, r7\n\t"
        "mov r2, r6\n\t"
        "bl __muldi3\n\t"
        "mov r7, r1\n\t"
        "mov r6, r0\n\t"
        "mov r1, r5\n\t"
        "mov r0, r4\n\t"
        "ldr r2, [sp, #76]\n\t"
        "ldr r3, [sp, #80]\n\t"
        "bl __muldi3\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "ldr r0, [sp, #84]\n\t"
        "ldr r1, [sp, #88]\n\t"
        "ldr r2, [sp, #76]\n\t"
        "ldr r3, [sp, #80]\n\t"
        "bl __muldi3\n\t"
        "str r0, [sp, #100]\n\t"
        "str r1, [sp, #104]\n\t"
        "mov r1, #0\n\t"
        "mov r2, #0\n\t"
        "str r1, [sp, #108]\n\t"
        "str r2, [sp, #112]\n\t"
        "mov r3, r7\n\t"
        "mov r2, r6\n\t"
        "add r2, r2, r4\n\t"
        "adc r3, r5\n\t"
        "cmp r7, r3\n\t"
        "bhi .Lmuldf3_144\n\t"
        "cmp r7, r3\n\t"
        "bne .Lmuldf3_14c\n\t"
        "cmp r6, r2\n\t"
        "bls .Lmuldf3_14c\n\t"
        ".Lmuldf3_144:\n\t"
        "ldr r5, .Lmuldf3_29c\n\t"
        "ldr r4, .Lmuldf3_298\n\t"
        "str r4, [sp, #108]\n\t"
        "str r5, [sp, #112]\n\t"
        ".Lmuldf3_14c:\n\t"
        "mov r1, r2\n\t"
        "mov r6, #0\n\t"
        "mov r7, r1\n\t"
        "ldr r0, [sp, #92]\n\t"
        "ldr r1, [sp, #96]\n\t"
        "add r6, r6, r0\n\t"
        "adc r7, r1\n\t"
        "cmp r1, r7\n\t"
        "bhi .Lmuldf3_168\n\t"
        "ldr r1, [sp, #96]\n\t"
        "cmp r1, r7\n\t"
        "bne .Lmuldf3_178\n\t"
        "cmp r0, r6\n\t"
        "bls .Lmuldf3_178\n\t"
        ".Lmuldf3_168:\n\t"
        "mov r0, #1\n\t"
        "mov r1, #0\n\t"
        "ldr r4, [sp, #108]\n\t"
        "ldr r5, [sp, #112]\n\t"
        "add r4, r4, r0\n\t"
        "adc r5, r1\n\t"
        "str r4, [sp, #108]\n\t"
        "str r5, [sp, #112]\n\t"
        ".Lmuldf3_178:\n\t"
        "mov r0, r3\n\t"
        "mov r2, r0\n\t"
        "mov r3, #0\n\t"
        "mov r5, r3\n\t"
        "mov r4, r2\n\t"
        "ldr r0, [sp, #100]\n\t"
        "ldr r1, [sp, #104]\n\t"
        "add r4, r4, r0\n\t"
        "adc r5, r1\n\t"
        "ldr r1, [sp, #108]\n\t"
        "ldr r2, [sp, #112]\n\t"
        "add r4, r4, r1\n\t"
        "adc r5, r2\n\t"
        "mov r0, r8\n\t"
        "ldr r2, [r0, #8]\n\t"
        "ldr r0, [sp, #28]\n\t"
        "add r2, r2, r0\n\t"
        "str r2, [sp, #48]\n\t"
        "mov r0, r8\n\t"
        "ldr r1, [r0, #4]\n\t"
        "ldr r0, [sp, #24]\n\t"
        "eor r1, r0\n\t"
        "neg r0, r1\n\t"
        "orr r0, r1\n\t"
        "lsr r0, r0, #31\n\t"
        "str r0, [sp, #44]\n\t"
        "add r2, #4\n\t"
        "str r2, [sp, #48]\n\t"
        "ldr r0, .Lmuldf3_2a0\n\t"
        "cmp r5, r0\n\t"
        "bls .Lmuldf3_1fa\n\t"
        "mov r1, #1\n\t"
        "mov r9, r1\n\t"
        "mov r8, r0\n\t"
        "mov r12, r2\n\t"
        ".Lmuldf3_1be:\n\t"
        "mov r2, #1\n\t"
        "add r12, r2\n\t"
        "mov r0, r9\n\t"
        "and r0, r4\n\t"
        "cmp r0, #0\n\t"
        "beq .Lmuldf3_1e4\n\t"
        "lsl r3, r7, #31\n\t"
        "lsr r2, r6, #1\n\t"
        "mov r0, r3\n\t"
        "orr r0, r2\n\t"
        "lsr r1, r7, #1\n\t"
        "mov r7, r1\n\t"
        "mov r6, r0\n\t"
        "mov r0, r6\n\t"
        "mov r1, #128\n\t"
        "lsl r1, r1, #24\n\t"
        "orr r1, r7\n\t"
        "mov r7, r1\n\t"
        "mov r6, r0\n\t"
        ".Lmuldf3_1e4:\n\t"
        "lsl r3, r5, #31\n\t"
        "lsr r2, r4, #1\n\t"
        "mov r0, r3\n\t"
        "orr r0, r2\n\t"
        "lsr r1, r5, #1\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "cmp r5, r8\n\t"
        "bhi .Lmuldf3_1be\n\t"
        "mov r0, r12\n\t"
        "str r0, [sp, #48]\n\t"
        ".Lmuldf3_1fa:\n\t"
        "ldr r0, .Lmuldf3_2a4\n\t"
        "cmp r5, r0\n\t"
        "bhi .Lmuldf3_24c\n\t"
        "mov r1, #128\n\t"
        "lsl r1, r1, #24\n\t"
        "mov r9, r1\n\t"
        "mov r8, r0\n\t"
        "ldr r2, [sp, #48]\n\t"
        "mov r12, r2\n\t"
        ".Lmuldf3_20c:\n\t"
        "mov r0, #1\n\t"
        "neg r0, r0\n\t"
        "add r12, r0\n\t"
        "lsr r3, r4, #31\n\t"
        "lsl r2, r5, #1\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r4, #1\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        "mov r0, #0\n\t"
        "mov r1, r9\n\t"
        "and r1, r7\n\t"
        "orr r0, r1\n\t"
        "cmp r0, #0\n\t"
        "beq .Lmuldf3_236\n\t"
        "mov r0, #1\n\t"
        "orr r0, r4\n\t"
        "mov r1, r5\n\t"
        "mov r5, r1\n\t"
        "mov r4, r0\n\t"
        ".Lmuldf3_236:\n\t"
        "lsr r3, r6, #31\n\t"
        "lsl r2, r7, #1\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r6, #1\n\t"
        "mov r7, r1\n\t"
        "mov r6, r0\n\t"
        "cmp r5, r8\n\t"
        "bls .Lmuldf3_20c\n\t"
        "mov r1, r12\n\t"
        "str r1, [sp, #48]\n\t"
        ".Lmuldf3_24c:\n\t"
        "mov r0, #255\n\t"
        "mov r1, r4\n\t"
        "and r1, r0\n\t"
        "mov r2, #0\n\t"
        "cmp r1, #128\n\t"
        "bne .Lmuldf3_27a\n\t"
        "cmp r2, #0\n\t"
        "bne .Lmuldf3_27a\n\t"
        "add r0, #1\n\t"
        "mov r1, r4\n\t"
        "and r1, r0\n\t"
        "mov r0, r2\n\t"
        "orr r0, r1\n\t"
        "cmp r0, #0\n\t"
        "bne .Lmuldf3_272\n\t"
        "mov r0, r7\n\t"
        "orr r0, r6\n\t"
        "cmp r0, #0\n\t"
        "beq .Lmuldf3_27a\n\t"
        ".Lmuldf3_272:\n\t"
        "mov r0, #128\n\t"
        "mov r1, #0\n\t"
        "add r4, r4, r0\n\t"
        "adc r5, r1\n\t"
        ".Lmuldf3_27a:\n\t"
        "str r4, [sp, #52]\n\t"
        "str r5, [sp, #56]\n\t"
        "mov r0, #3\n\t"
        "mov r2, r10\n\t"
        "str r0, [r2, #0]\n\t"
        "add r0, sp, #40\n\t"
        ".Lmuldf3_286:\n\t"
        "bl __pack_d\n\t"
        "add sp, #116\n\t"
        "pop {r3-r5}\n\t"
        "mov r8, r3\n\t"
        "mov r9, r4\n\t"
        "mov r10, r5\n\t"
        "pop {r4-r7, pc}\n\t"
        ".hword 0x0000\n\t"
        ".Lmuldf3_298:\n\t"
        ".word 0x00000000\n\t"
        ".Lmuldf3_29c:\n\t"
        ".word 0x00000001\n\t"
        ".Lmuldf3_2a0:\n\t"
        ".word 0x1FFFFFFF\n\t"
        ".Lmuldf3_2a4:\n\t"
        ".word 0x0FFFFFFF");
#else
    unsigned int aWords[2], bWords[2];
    struct kit_double_parts aParts, bParts;
    const struct kit_double_parts *product;
    unsigned long long least, outer, inner, middle, most = 0, low = 0, high = 0;
    int digits = 0;

    aWords[0] = aHigh;
    aWords[1] = aLow;
    bWords[0] = bHigh;
    bWords[1] = bLow;
    __unpack_d(aWords, &aParts);
    __unpack_d(bWords, &bParts);
    aParts.sign = bParts.sign = aParts.sign != bParts.sign;
    if (aParts.kind <= KIT_FP_QUIET_NAN) {
        product = &aParts;
    } else if (bParts.kind <= KIT_FP_QUIET_NAN) {
        product = &bParts;
    } else if (aParts.kind == KIT_FP_INFINITY) {
        product = bParts.kind == KIT_FP_ZERO ? &__thenan_df : &aParts;
    } else if (bParts.kind == KIT_FP_INFINITY) {
        product = aParts.kind == KIT_FP_ZERO ? &__thenan_df : &bParts;
    } else if (aParts.kind == KIT_FP_ZERO) {
        product = &aParts;
    } else if (bParts.kind == KIT_FP_ZERO) {
        product = &bParts;
    } else {
        // the digits' whole product, 128 bits in two halves, from the four products of their words
        digits = 1;
        least = __muldi3(bParts.fraction[0], 0, aParts.fraction[0], 0);
        outer = __muldi3(bParts.fraction[1], 0, aParts.fraction[0], 0);
        inner = __muldi3(bParts.fraction[0], 0, aParts.fraction[1], 0);
        most = __muldi3(bParts.fraction[1], 0, aParts.fraction[1], 0);
        middle = outer + inner;
        high = middle < outer ? 1ull << 32 : 0;
        low = least + (middle << 32);
        if (low < least) {
            high++;
        }
        high += (middle >> 32) + most;

        aParts.exp += bParts.exp + 4;
        while ((unsigned int)(high >> 32) > 0x1FFFFFFF) {
            aParts.exp++;
            if (high & 1) {
                low = low >> 1 | 1ull << 63;
            }
            high >>= 1;
        }
        while ((unsigned int)(high >> 32) <= 0x0FFFFFFF) {
            aParts.exp--;
            high <<= 1;
            if (low & 1ull << 63) {
                high |= 1;
            }
            low <<= 1;
        }
        // halfway between two, with an odd last digit or anything left under it, goes up
        if ((high & 0xFF) == 0x80 && ((high & 0x100) || low != 0)) {
            high += 0x80;
        }
        aParts.fraction[0] = (unsigned int)high;
        aParts.fraction[1] = (unsigned int)(high >> 32);
        aParts.kind = KIT_FP_NUMBER;
        product = &aParts;
    }
    return __pack_d(product);
#endif
}

/**
 * __fpcmp_parts_d: which of two doubles taken apart is larger: 1 when `a` is, -1 when `b` is and 0 when they're equal.
 * A number that isn't one makes it 1, two infinities give their signs' difference, and zeros of either sign are equal.
 */
int __fpcmp_parts_d(const struct kit_double_parts *a, const struct kit_double_parts *b)
{
#ifdef MATCHING
    asm(
        "push {r4-r6, lr}\n\t"
        "mov r5, r0\n\t"
        "mov r6, r1\n\t"
        "mov r0, #0\n\t"
        "ldr r1, [r5, #0]\n\t"
        "cmp r1, #1\n\t"
        "bhi .Lfpcmp_parts_d_10\n\t"
        "mov r0, #1\n\t"
        ".Lfpcmp_parts_d_10:\n\t"
        "cmp r0, #0\n\t"
        "bne .Lfpcmp_parts_d_22\n\t"
        "mov r0, #0\n\t"
        "ldr r2, [r6, #0]\n\t"
        "cmp r2, #1\n\t"
        "bhi .Lfpcmp_parts_d_1e\n\t"
        "mov r0, #1\n\t"
        ".Lfpcmp_parts_d_1e:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_26\n\t"
        ".Lfpcmp_parts_d_22:\n\t"
        "mov r0, #1\n\t"
        "b .Lfpcmp_parts_d_fc\n\t"
        ".Lfpcmp_parts_d_26:\n\t"
        "mov r0, #0\n\t"
        "cmp r1, #4\n\t"
        "bne .Lfpcmp_parts_d_2e\n\t"
        "mov r0, #1\n\t"
        ".Lfpcmp_parts_d_2e:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_46\n\t"
        "mov r0, #0\n\t"
        "cmp r2, #4\n\t"
        "bne .Lfpcmp_parts_d_3a\n\t"
        "mov r0, #1\n\t"
        ".Lfpcmp_parts_d_3a:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_46\n\t"
        "ldr r0, [r6, #4]\n\t"
        "ldr r1, [r5, #4]\n\t"
        "sub r0, r0, r1\n\t"
        "b .Lfpcmp_parts_d_fc\n\t"
        ".Lfpcmp_parts_d_46:\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [r5, #0]\n\t"
        "cmp r0, #4\n\t"
        "bne .Lfpcmp_parts_d_50\n\t"
        "mov r1, #1\n\t"
        ".Lfpcmp_parts_d_50:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpcmp_parts_d_9e\n\t"
        "mov r1, #0\n\t"
        "cmp r2, #4\n\t"
        "bne .Lfpcmp_parts_d_5c\n\t"
        "mov r1, #1\n\t"
        ".Lfpcmp_parts_d_5c:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpcmp_parts_d_6e\n\t"
        ".Lfpcmp_parts_d_60:\n\t"
        "ldr r0, [r6, #4]\n\t"
        "mov r1, #1\n\t"
        "neg r1, r1\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_a8\n\t"
        "mov r1, #1\n\t"
        "b .Lfpcmp_parts_d_a8\n\t"
        ".Lfpcmp_parts_d_6e:\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfpcmp_parts_d_76\n\t"
        "mov r1, #1\n\t"
        ".Lfpcmp_parts_d_76:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpcmp_parts_d_86\n\t"
        "mov r1, #0\n\t"
        "cmp r2, #2\n\t"
        "bne .Lfpcmp_parts_d_82\n\t"
        "mov r1, #1\n\t"
        ".Lfpcmp_parts_d_82:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpcmp_parts_d_fa\n\t"
        ".Lfpcmp_parts_d_86:\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfpcmp_parts_d_8e\n\t"
        "mov r1, #1\n\t"
        ".Lfpcmp_parts_d_8e:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpcmp_parts_d_60\n\t"
        "mov r0, #0\n\t"
        "cmp r2, #2\n\t"
        "bne .Lfpcmp_parts_d_9a\n\t"
        "mov r0, #1\n\t"
        ".Lfpcmp_parts_d_9a:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_ac\n\t"
        ".Lfpcmp_parts_d_9e:\n\t"
        "ldr r0, [r5, #4]\n\t"
        "mov r1, #1\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpcmp_parts_d_a8\n\t"
        "sub r1, #2\n\t"
        ".Lfpcmp_parts_d_a8:\n\t"
        "mov r0, r1\n\t"
        "b .Lfpcmp_parts_d_fc\n\t"
        ".Lfpcmp_parts_d_ac:\n\t"
        "ldr r0, [r6, #4]\n\t"
        "ldr r4, [r5, #4]\n\t"
        "cmp r4, r0\n\t"
        "beq .Lfpcmp_parts_d_be\n\t"
        ".Lfpcmp_parts_d_b4:\n\t"
        "mov r0, #1\n\t"
        "cmp r4, #0\n\t"
        "beq .Lfpcmp_parts_d_fc\n\t"
        "sub r0, #2\n\t"
        "b .Lfpcmp_parts_d_fc\n\t"
        ".Lfpcmp_parts_d_be:\n\t"
        "ldr r1, [r5, #8]\n\t"
        "ldr r0, [r6, #8]\n\t"
        "cmp r1, r0\n\t"
        "bgt .Lfpcmp_parts_d_b4\n\t"
        "cmp r1, r0\n\t"
        "bge .Lfpcmp_parts_d_d6\n\t"
        ".Lfpcmp_parts_d_ca:\n\t"
        "mov r0, #1\n\t"
        "neg r0, r0\n\t"
        "cmp r4, #0\n\t"
        "beq .Lfpcmp_parts_d_fc\n\t"
        "mov r0, #1\n\t"
        "b .Lfpcmp_parts_d_fc\n\t"
        ".Lfpcmp_parts_d_d6:\n\t"
        "ldr r3, [r5, #16]\n\t"
        "ldr r2, [r6, #16]\n\t"
        "cmp r3, r2\n\t"
        "bhi .Lfpcmp_parts_d_b4\n\t"
        "cmp r3, r2\n\t"
        "bne .Lfpcmp_parts_d_ea\n\t"
        "ldr r1, [r5, #12]\n\t"
        "ldr r0, [r6, #12]\n\t"
        "cmp r1, r0\n\t"
        "bhi .Lfpcmp_parts_d_b4\n\t"
        ".Lfpcmp_parts_d_ea:\n\t"
        "cmp r2, r3\n\t"
        "bhi .Lfpcmp_parts_d_ca\n\t"
        "cmp r2, r3\n\t"
        "bne .Lfpcmp_parts_d_fa\n\t"
        "ldr r1, [r6, #12]\n\t"
        "ldr r0, [r5, #12]\n\t"
        "cmp r1, r0\n\t"
        "bhi .Lfpcmp_parts_d_ca\n\t"
        ".Lfpcmp_parts_d_fa:\n\t"
        "mov r0, #0\n\t"
        ".Lfpcmp_parts_d_fc:\n\t"
        "pop {r4-r6, pc}");
#else
    if (a->kind <= KIT_FP_QUIET_NAN || b->kind <= KIT_FP_QUIET_NAN) {
        return 1;
    }
    if (a->kind == KIT_FP_INFINITY && b->kind == KIT_FP_INFINITY) {
        return b->sign - a->sign;
    }
    if (a->kind == KIT_FP_INFINITY) {
        return a->sign ? -1 : 1;
    }
    if (b->kind == KIT_FP_INFINITY) {
        return b->sign ? 1 : -1;
    }
    if (a->kind == KIT_FP_ZERO && b->kind == KIT_FP_ZERO) {
        return 0;
    }
    if (a->kind == KIT_FP_ZERO) {
        return b->sign ? 1 : -1;
    }
    if (b->kind == KIT_FP_ZERO) {
        return a->sign ? -1 : 1;
    }
    if (a->sign != b->sign) {
        return a->sign ? -1 : 1;
    }
    if (a->exp > b->exp) {
        return a->sign ? -1 : 1;
    }
    if (a->exp < b->exp) {
        return a->sign ? 1 : -1;
    }
    if (a->fraction[1] > b->fraction[1] || (a->fraction[1] == b->fraction[1] && a->fraction[0] > b->fraction[0])) {
        return a->sign ? -1 : 1;
    }
    if (b->fraction[1] > a->fraction[1] || (b->fraction[1] == a->fraction[1] && b->fraction[0] > a->fraction[0])) {
        return a->sign ? 1 : -1;
    }
    return 0;
#endif
}

/** __gtdf2: above 0 when the double `a` is larger than `b`, and -1 when either isn't a number. */
int __gtdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
#ifdef MATCHING
    asm(
        "push {r4, lr}\n\t"
        "sub sp, #56\n\t"
        "str r0, [sp, #40]\n\t"
        "str r1, [sp, #44]\n\t"
        "str r2, [sp, #48]\n\t"
        "str r3, [sp, #52]\n\t"
        "add r0, sp, #40\n\t"
        "mov r1, sp\n\t"
        "bl __unpack_d\n\t"
        "add r0, sp, #48\n\t"
        "add r4, sp, #20\n\t"
        "mov r1, r4\n\t"
        "bl __unpack_d\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [sp, #0]\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lgtdf2_28\n\t"
        "mov r1, #1\n\t"
        ".Lgtdf2_28:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lgtdf2_3a\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [sp, #20]\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lgtdf2_36\n\t"
        "mov r1, #1\n\t"
        ".Lgtdf2_36:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lgtdf2_40\n\t"
        ".Lgtdf2_3a:\n\t"
        "mov r0, #1\n\t"
        "neg r0, r0\n\t"
        "b .Lgtdf2_48\n\t"
        ".Lgtdf2_40:\n\t"
        "mov r0, sp\n\t"
        "mov r1, r4\n\t"
        "bl __fpcmp_parts_d\n\t"
        ".Lgtdf2_48:\n\t"
        "add sp, #56\n\t"
        "pop {r4, pc}");
#else
    unsigned int aWords[2], bWords[2];
    struct kit_double_parts a, b;

    aWords[0] = aHigh;
    aWords[1] = aLow;
    bWords[0] = bHigh;
    bWords[1] = bLow;
    __unpack_d(aWords, &a);
    __unpack_d(bWords, &b);
    if (a.kind <= KIT_FP_QUIET_NAN || b.kind <= KIT_FP_QUIET_NAN) {
        return -1;
    }
    return __fpcmp_parts_d(&a, &b);
#endif
}

/** __floatsidf: the whole number `value` as a double, its digits moved up to bit 60. */
unsigned long long __floatsidf(int value)
{
#ifdef MATCHING
    asm(
        "push {r4-r5, lr}\n\t"
        "sub sp, #20\n\t"
        "mov r2, r0\n\t"
        "mov r0, #3\n\t"
        "str r0, [sp, #0]\n\t"
        "lsr r1, r2, #31\n\t"
        "str r1, [sp, #4]\n\t"
        "cmp r2, #0\n\t"
        "bne .Lfloatsidf_18\n\t"
        "mov r0, #2\n\t"
        "str r0, [sp, #0]\n\t"
        "b .Lfloatsidf_6e\n\t"
        ".Lfloatsidf_18:\n\t"
        "mov r0, #60\n\t"
        "str r0, [sp, #8]\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfloatsidf_3e\n\t"
        "mov r0, #128\n\t"
        "lsl r0, r0, #24\n\t"
        "cmp r2, r0\n\t"
        "bne .Lfloatsidf_38\n\t"
        "ldr r1, .Lfloatsidf_34\n\t"
        "ldr r0, .Lfloatsidf_30\n\t"
        "b .Lfloatsidf_74\n\t"
        ".hword 0x0000\n\t"
        ".Lfloatsidf_30:\n\t"
        ".word 0xC1E00000\n\t"
        ".Lfloatsidf_34:\n\t"
        ".word 0x00000000\n\t"
        ".Lfloatsidf_38:\n\t"
        "neg r0, r2\n\t"
        "asr r1, r0, #31\n\t"
        "b .Lfloatsidf_42\n\t"
        ".Lfloatsidf_3e:\n\t"
        "mov r0, r2\n\t"
        "asr r1, r2, #31\n\t"
        ".Lfloatsidf_42:\n\t"
        "str r0, [sp, #12]\n\t"
        "str r1, [sp, #16]\n\t"
        "ldr r0, [sp, #16]\n\t"
        "ldr r1, .Lfloatsidf_78\n\t"
        "cmp r0, r1\n\t"
        "bhi .Lfloatsidf_6e\n\t"
        "mov r5, r1\n\t"
        "ldr r4, [sp, #8]\n\t"
        ".Lfloatsidf_52:\n\t"
        "ldr r0, [sp, #12]\n\t"
        "ldr r1, [sp, #16]\n\t"
        "lsr r3, r0, #31\n\t"
        "lsl r2, r1, #1\n\t"
        "mov r1, r3\n\t"
        "orr r1, r2\n\t"
        "lsl r0, r0, #1\n\t"
        "str r0, [sp, #12]\n\t"
        "str r1, [sp, #16]\n\t"
        "sub r4, #1\n\t"
        "ldr r0, [sp, #16]\n\t"
        "cmp r0, r5\n\t"
        "bls .Lfloatsidf_52\n\t"
        "str r4, [sp, #8]\n\t"
        ".Lfloatsidf_6e:\n\t"
        "mov r0, sp\n\t"
        "bl __pack_d\n\t"
        ".Lfloatsidf_74:\n\t"
        "add sp, #20\n\t"
        "pop {r4-r5, pc}\n\t"
        ".Lfloatsidf_78:\n\t"
        ".word 0x0FFFFFFF");
#else
    struct kit_double_parts parts;
    unsigned long long fraction;

    parts.kind = KIT_FP_NUMBER;
    parts.sign = (unsigned int)value >> 31;
    parts.exp = 0;
    parts.fraction[0] = 0;
    parts.fraction[1] = 0;
    if (value == 0) {
        parts.kind = KIT_FP_ZERO;
    } else {
        parts.exp = 60;
        if (parts.sign) {
            // the lowest number has no positive one: its double, -2 to the 31st, high word first
            if (value == (int)0x80000000) {
                return 0xC1E00000u;
            }
            fraction = (unsigned long long)(long long)-value;
        } else {
            fraction = (unsigned long long)(long long)value;
        }
        while ((unsigned int)(fraction >> 32) <= 0x0FFFFFFF) {
            fraction <<= 1;
            parts.exp--;
        }
        parts.fraction[0] = (unsigned int)fraction;
        parts.fraction[1] = (unsigned int)(fraction >> 32);
    }
    return __pack_d(&parts);
#endif
}

/** __fixdfsi: a double, given in two words, as a whole number, its digits after the point dropped: 0 for a
 *  number that isn't one, and the largest or the lowest whole number for one too large either way. */
int __fixdfsi(unsigned int high, unsigned int low)
{
#ifdef MATCHING
    asm(
        "push {lr}\n\t"
        "sub sp, #28\n\t"
        "str r0, [sp, #20]\n\t"
        "str r1, [sp, #24]\n\t"
        "add r0, sp, #20\n\t"
        "mov r1, sp\n\t"
        "bl __unpack_d\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [sp, #0]\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfixdfsi_1a\n\t"
        "mov r1, #1\n\t"
        ".Lfixdfsi_1a:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfixdfsi_4e\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lfixdfsi_26\n\t"
        "mov r1, #1\n\t"
        ".Lfixdfsi_26:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfixdfsi_4e\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lfixdfsi_32\n\t"
        "mov r1, #1\n\t"
        ".Lfixdfsi_32:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfixdfsi_48\n\t"
        ".Lfixdfsi_36:\n\t"
        "ldr r0, [sp, #4]\n\t"
        "ldr r1, .Lfixdfsi_44\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfixdfsi_6c\n\t"
        "add r1, #1\n\t"
        "b .Lfixdfsi_6c\n\t"
        ".hword 0x0000\n\t"
        ".Lfixdfsi_44:\n\t"
        ".word 0x7FFFFFFF\n\t"
        ".Lfixdfsi_48:\n\t"
        "ldr r0, [sp, #8]\n\t"
        "cmp r0, #0\n\t"
        "bge .Lfixdfsi_52\n\t"
        ".Lfixdfsi_4e:\n\t"
        "mov r0, #0\n\t"
        "b .Lfixdfsi_6e\n\t"
        ".Lfixdfsi_52:\n\t"
        "cmp r0, #30\n\t"
        "bgt .Lfixdfsi_36\n\t"
        "mov r2, #60\n\t"
        "sub r2, r2, r0\n\t"
        "ldr r0, [sp, #12]\n\t"
        "ldr r1, [sp, #16]\n\t"
        "bl __lshrdi3\n\t"
        "mov r1, r0\n\t"
        "ldr r0, [sp, #4]\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfixdfsi_6c\n\t"
        "neg r1, r1\n\t"
        ".Lfixdfsi_6c:\n\t"
        "mov r0, r1\n\t"
        ".Lfixdfsi_6e:\n\t"
        "add sp, #28\n\t"
        "pop {pc}");
#else
    unsigned int words[2];
    struct kit_double_parts parts;

    words[0] = high;
    words[1] = low;
    __unpack_d(words, &parts);
    if (parts.kind == KIT_FP_ZERO || parts.kind <= KIT_FP_QUIET_NAN) {
        return 0;
    }
    if (parts.kind != KIT_FP_INFINITY) {
        if (parts.exp < 0) {
            return 0;
        }
        if (parts.exp <= 30) {
            unsigned int whole = (unsigned int)__lshrdi3(parts.fraction[0], parts.fraction[1], 60 - parts.exp);
            return parts.sign ? -(int)whole : (int)whole;
        }
    }
    return parts.sign ? (int)0x80000000 : 0x7FFFFFFF;
#endif
}

/**
 * __pack_f: a float put back together from its parts: the digits rounded to the nearest, a tie to the even one, and
 * moved up a power where rounding carried. A power too small leaves the number's digits shifted down with no rounding,
 * one too large an infinity.
 */
unsigned int __pack_f(const struct kit_float_parts *parts)
{
#ifdef MATCHING
    asm(
        "push {r4-r6, lr}\n\t"
        "ldr r2, [r0, #12]\n\t"
        "ldr r6, [r0, #4]\n\t"
        "mov r5, #0\n\t"
        "mov r1, #0\n\t"
        "ldr r3, [r0, #0]\n\t"
        "cmp r3, #1\n\t"
        "bhi .Lpack_f_12\n\t"
        "mov r1, #1\n\t"
        ".Lpack_f_12:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lpack_f_20\n\t"
        "mov r5, #255\n\t"
        "mov r0, #128\n\t"
        "lsl r0, r0, #13\n\t"
        "orr r2, r0\n\t"
        "b .Lpack_f_86\n\t"
        ".Lpack_f_20:\n\t"
        "mov r1, #0\n\t"
        "cmp r3, #4\n\t"
        "bne .Lpack_f_28\n\t"
        "mov r1, #1\n\t"
        ".Lpack_f_28:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lpack_f_5c\n\t"
        "mov r1, #0\n\t"
        "cmp r3, #2\n\t"
        "bne .Lpack_f_34\n\t"
        "mov r1, #1\n\t"
        ".Lpack_f_34:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lpack_f_3c\n\t"
        "mov r2, #0\n\t"
        "b .Lpack_f_86\n\t"
        ".Lpack_f_3c:\n\t"
        "cmp r2, #0\n\t"
        "beq .Lpack_f_86\n\t"
        "ldr r0, [r0, #8]\n\t"
        "mov r3, #126\n\t"
        "neg r3, r3\n\t"
        "cmp r0, r3\n\t"
        "bge .Lpack_f_58\n\t"
        "sub r0, r3, r0\n\t"
        "cmp r0, #25\n\t"
        "ble .Lpack_f_54\n\t"
        "mov r2, #0\n\t"
        "b .Lpack_f_84\n\t"
        ".Lpack_f_54:\n\t"
        "lsr r2, r0\n\t"
        "b .Lpack_f_84\n\t"
        ".Lpack_f_58:\n\t"
        "cmp r0, #127\n\t"
        "ble .Lpack_f_62\n\t"
        ".Lpack_f_5c:\n\t"
        "mov r5, #255\n\t"
        "mov r2, #0\n\t"
        "b .Lpack_f_86\n\t"
        ".Lpack_f_62:\n\t"
        "mov r5, r0\n\t"
        "add r5, #127\n\t"
        "mov r0, #127\n\t"
        "and r0, r2\n\t"
        "cmp r0, #64\n\t"
        "bne .Lpack_f_7a\n\t"
        "mov r0, #128\n\t"
        "and r0, r2\n\t"
        "cmp r0, #0\n\t"
        "beq .Lpack_f_7c\n\t"
        "add r2, #64\n\t"
        "b .Lpack_f_7c\n\t"
        ".Lpack_f_7a:\n\t"
        "add r2, #63\n\t"
        ".Lpack_f_7c:\n\t"
        "cmp r2, #0\n\t"
        "bge .Lpack_f_84\n\t"
        "lsr r2, r2, #1\n\t"
        "add r5, #1\n\t"
        ".Lpack_f_84:\n\t"
        "lsr r2, r2, #7\n\t"
        ".Lpack_f_86:\n\t"
        "ldr r0, .Lpack_f_a8\n\t"
        "and r2, r0\n\t"
        "ldr r0, .Lpack_f_ac\n\t"
        "and r4, r0\n\t"
        "orr r4, r2\n\t"
        "mov r0, #255\n\t"
        "and r5, r0\n\t"
        "lsl r1, r5, #23\n\t"
        "ldr r0, .Lpack_f_b0\n\t"
        "and r4, r0\n\t"
        "orr r4, r1\n\t"
        "lsl r1, r6, #31\n\t"
        "ldr r0, .Lpack_f_b4\n\t"
        "and r4, r0\n\t"
        "orr r4, r1\n\t"
        "mov r0, r4\n\t"
        "pop {r4-r6, pc}\n\t"
        ".Lpack_f_a8:\n\t"
        ".word 0x007FFFFF\n\t"
        ".Lpack_f_ac:\n\t"
        ".word 0xFF800000\n\t"
        ".Lpack_f_b0:\n\t"
        ".word 0x807FFFFF\n\t"
        ".Lpack_f_b4:\n\t"
        ".word 0x7FFFFFFF");
#else
    unsigned int fraction = parts->fraction, exp = 0;

    if (parts->kind <= KIT_FP_QUIET_NAN) {
        exp = 0xFF;
        fraction |= 0x100000;
    } else if (parts->kind == KIT_FP_INFINITY) {
        exp = 0xFF;
        fraction = 0;
    } else if (parts->kind == KIT_FP_ZERO) {
        fraction = 0;
    } else if (fraction != 0) {
        if (parts->exp < -126) {
            int shift = -126 - parts->exp;
            fraction = shift > 25 ? 0 : fraction >> shift;
            fraction >>= 7;
        } else if (parts->exp > 127) {
            exp = 0xFF;
            fraction = 0;
        } else {
            exp = parts->exp + 127;
            if ((fraction & 0x7F) == 0x40) {
                if (fraction & 0x80) {
                    fraction += 0x40;
                }
            } else {
                fraction += 0x3F;
            }
            if ((int)fraction < 0) {
                fraction >>= 1;
                exp++;
            }
            fraction >>= 7;
        }
    }
    return (fraction & 0x7FFFFF) | (exp & 0xFF) << 23 | parts->sign << 31;
#endif
}

/**
 * __unpack_f: the float at `word` taken apart into `parts`: a number too small for its power has its digits moved up to
 * the top and its power taken down with them. A zero or an infinity is given only its kind and sign, and a number that
 * isn't one keeps its digits as they were.
 */
void __unpack_f(const unsigned int *word, struct kit_float_parts *parts)
{
#ifdef MATCHING
    asm(
        "push {r4, lr}\n\t"
        "mov r3, r1\n\t"
        "ldr r0, [r0, #0]\n\t"
        "lsl r1, r0, #9\n\t"
        "lsr r2, r1, #9\n\t"
        "lsl r1, r0, #1\n\t"
        "lsr r1, r1, #24\n\t"
        "lsr r0, r0, #31\n\t"
        "str r0, [r3, #4]\n\t"
        "cmp r1, #0\n\t"
        "bne .Lunpack_f_44\n\t"
        "cmp r2, #0\n\t"
        "bne .Lunpack_f_20\n\t"
        "mov r0, #2\n\t"
        "str r0, [r3, #0]\n\t"
        "b .Lunpack_f_78\n\t"
        ".Lunpack_f_20:\n\t"
        "mov r4, r1\n\t"
        "sub r4, #126\n\t"
        "str r4, [r3, #8]\n\t"
        "lsl r2, r2, #7\n\t"
        "mov r0, #3\n\t"
        "str r0, [r3, #0]\n\t"
        "ldr r1, .Lunpack_f_40\n\t"
        "cmp r2, r1\n\t"
        "bhi .Lunpack_f_60\n\t"
        "mov r0, r4\n\t"
        ".Lunpack_f_34:\n\t"
        "lsl r2, r2, #1\n\t"
        "sub r0, #1\n\t"
        "cmp r2, r1\n\t"
        "bls .Lunpack_f_34\n\t"
        "str r0, [r3, #8]\n\t"
        "b .Lunpack_f_60\n\t"
        ".Lunpack_f_40:\n\t"
        ".word 0x3FFFFFFF\n\t"
        ".Lunpack_f_44:\n\t"
        "cmp r1, #255\n\t"
        "bne .Lunpack_f_64\n\t"
        "cmp r2, #0\n\t"
        "bne .Lunpack_f_52\n\t"
        "mov r0, #4\n\t"
        "str r0, [r3, #0]\n\t"
        "b .Lunpack_f_78\n\t"
        ".Lunpack_f_52:\n\t"
        "mov r0, #128\n\t"
        "lsl r0, r0, #13\n\t"
        "and r0, r2\n\t"
        "cmp r0, #0\n\t"
        "beq .Lunpack_f_5e\n\t"
        "mov r0, #1\n\t"
        ".Lunpack_f_5e:\n\t"
        "str r0, [r3, #0]\n\t"
        ".Lunpack_f_60:\n\t"
        "str r2, [r3, #12]\n\t"
        "b .Lunpack_f_78\n\t"
        ".Lunpack_f_64:\n\t"
        "mov r0, r1\n\t"
        "sub r0, #127\n\t"
        "str r0, [r3, #8]\n\t"
        "mov r0, #3\n\t"
        "str r0, [r3, #0]\n\t"
        "lsl r0, r2, #7\n\t"
        "mov r1, #128\n\t"
        "lsl r1, r1, #23\n\t"
        "orr r0, r1\n\t"
        "str r0, [r3, #12]\n\t"
        ".Lunpack_f_78:\n\t"
        "pop {r4, pc}");
#else
    unsigned int fraction = *word & 0x7FFFFF, exp = *word >> 23 & 0xFF;

    parts->sign = *word >> 31;
    if (exp == 0) {
        if (fraction == 0) {
            parts->kind = KIT_FP_ZERO;
            return;
        }
        parts->exp = -126;
        fraction <<= 7;
        parts->kind = KIT_FP_NUMBER;
        while (fraction <= 0x3FFFFFFF) {
            fraction <<= 1;
            parts->exp--;
        }
    } else if (exp == 0xFF) {
        if (fraction == 0) {
            parts->kind = KIT_FP_INFINITY;
            return;
        }
        parts->kind = fraction & 0x100000 ? KIT_FP_QUIET_NAN : KIT_FP_SIGNALING_NAN;
    } else {
        parts->exp = exp - 127;
        parts->kind = KIT_FP_NUMBER;
        fraction = fraction << 7 | 0x40000000;
    }
    parts->fraction = fraction;
#endif
}

/**
 * _fpadd_parts_f: the sum of two floats taken apart, which the library's routine has no name of its own for. A number
 * that isn't one or an infinity is the sum as it is, two infinities of opposite signs aren't a number, and a zero
 * leaves the other. Otherwise the smaller's digits are moved down to the larger's power a bit at a time, any bit lost
 * kept in the lowest, or dropped when they're more than 31 apart, and the sum's digits are put in `sum`, moved up to
 * the top after a difference, or down a bit if they carried.
 */
struct kit_float_parts *_fpadd_parts_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                       struct kit_float_parts *sum)
{
#ifdef MATCHING
    asm(
        "push {r4-r7, lr}\n\t"
        "mov r7, r8\n\t"
        "push {r7}\n\t"
        "mov r6, r0\n\t"
        "mov r7, r1\n\t"
        "mov r5, r2\n\t"
        "mov r0, #0\n\t"
        "ldr r2, [r6, #0]\n\t"
        "cmp r2, #1\n\t"
        "bhi .Lfpadd_parts_f_16\n\t"
        "mov r0, #1\n\t"
        ".Lfpadd_parts_f_16:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpadd_parts_f_1e\n\t"
        ".Lfpadd_parts_f_1a:\n\t"
        "mov r0, r6\n\t"
        "b .Lfpadd_parts_f_174\n\t"
        ".Lfpadd_parts_f_1e:\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [r7, #0]\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lfpadd_parts_f_28\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_28:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpadd_parts_f_9c\n\t"
        "mov r1, #0\n\t"
        "cmp r2, #4\n\t"
        "bne .Lfpadd_parts_f_34\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_34:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpadd_parts_f_54\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lfpadd_parts_f_40\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_40:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpadd_parts_f_1a\n\t"
        "ldr r1, [r6, #4]\n\t"
        "ldr r0, [r7, #4]\n\t"
        "cmp r1, r0\n\t"
        "beq .Lfpadd_parts_f_1a\n\t"
        "ldr r0, .Lfpadd_parts_f_50\n\t"
        "b .Lfpadd_parts_f_174\n\t"
        ".Lfpadd_parts_f_50:\n\t"
        ".word __thenan_sf\n\t"
        ".Lfpadd_parts_f_54:\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lfpadd_parts_f_5c\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_5c:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpadd_parts_f_9c\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfpadd_parts_f_68\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_68:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpadd_parts_f_8e\n\t"
        "mov r0, #0\n\t"
        "cmp r2, #2\n\t"
        "bne .Lfpadd_parts_f_74\n\t"
        "mov r0, #1\n\t"
        ".Lfpadd_parts_f_74:\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfpadd_parts_f_1a\n\t"
        "mov r1, r5\n\t"
        "mov r0, r6\n\t"
        "ldmia r0!, {r2-r4}\n\t"
        "stmia r1!, {r2-r4}\n\t"
        "ldr r0, [r0, #0]\n\t"
        "str r0, [r1, #0]\n\t"
        "ldr r0, [r6, #4]\n\t"
        "ldr r1, [r7, #4]\n\t"
        "and r0, r1\n\t"
        "str r0, [r5, #4]\n\t"
        "b .Lfpadd_parts_f_172\n\t"
        ".Lfpadd_parts_f_8e:\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [r6, #0]\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfpadd_parts_f_98\n\t"
        "mov r1, #1\n\t"
        ".Lfpadd_parts_f_98:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfpadd_parts_f_a0\n\t"
        ".Lfpadd_parts_f_9c:\n\t"
        "mov r0, r7\n\t"
        "b .Lfpadd_parts_f_174\n\t"
        ".Lfpadd_parts_f_a0:\n\t"
        "ldr r1, [r6, #8]\n\t"
        "ldr r3, [r7, #8]\n\t"
        "ldr r2, [r6, #12]\n\t"
        "ldr r4, [r7, #12]\n\t"
        "sub r0, r1, r3\n\t"
        "cmp r0, #0\n\t"
        "bge .Lfpadd_parts_f_b0\n\t"
        "neg r0, r0\n\t"
        ".Lfpadd_parts_f_b0:\n\t"
        "cmp r0, #31\n\t"
        "bgt .Lfpadd_parts_f_f4\n\t"
        "ldr r6, [r6, #4]\n\t"
        "ldr r7, [r7, #4]\n\t"
        "mov r8, r7\n\t"
        "cmp r1, r3\n\t"
        "ble .Lfpadd_parts_f_d6\n\t"
        "mov r7, #1\n\t"
        "mov r12, r7\n\t"
        "sub r3, r1, r3\n\t"
        ".Lfpadd_parts_f_c4:\n\t"
        "sub r3, #1\n\t"
        "mov r0, r4\n\t"
        "mov r7, r12\n\t"
        "and r0, r7\n\t"
        "lsr r4, r4, #1\n\t"
        "orr r4, r0\n\t"
        "cmp r3, #0\n\t"
        "bne .Lfpadd_parts_f_c4\n\t"
        "mov r3, r1\n\t"
        ".Lfpadd_parts_f_d6:\n\t"
        "cmp r3, r1\n\t"
        "ble .Lfpadd_parts_f_106\n\t"
        "mov r0, #1\n\t"
        "mov r12, r0\n\t"
        "sub r1, r3, r1\n\t"
        ".Lfpadd_parts_f_e0:\n\t"
        "sub r1, #1\n\t"
        "mov r0, r2\n\t"
        "mov r7, r12\n\t"
        "and r0, r7\n\t"
        "lsr r2, r2, #1\n\t"
        "orr r2, r0\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfpadd_parts_f_e0\n\t"
        "mov r1, r3\n\t"
        "b .Lfpadd_parts_f_106\n\t"
        ".Lfpadd_parts_f_f4:\n\t"
        "cmp r1, r3\n\t"
        "ble .Lfpadd_parts_f_fc\n\t"
        "mov r4, #0\n\t"
        "b .Lfpadd_parts_f_100\n\t"
        ".Lfpadd_parts_f_fc:\n\t"
        "mov r1, r3\n\t"
        "mov r2, #0\n\t"
        ".Lfpadd_parts_f_100:\n\t"
        "ldr r6, [r6, #4]\n\t"
        "ldr r7, [r7, #4]\n\t"
        "mov r8, r7\n\t"
        ".Lfpadd_parts_f_106:\n\t"
        "cmp r6, r8\n\t"
        "beq .Lfpadd_parts_f_150\n\t"
        "cmp r6, #0\n\t"
        "beq .Lfpadd_parts_f_112\n\t"
        "sub r3, r4, r2\n\t"
        "b .Lfpadd_parts_f_114\n\t"
        ".Lfpadd_parts_f_112:\n\t"
        "sub r3, r2, r4\n\t"
        ".Lfpadd_parts_f_114:\n\t"
        "cmp r3, #0\n\t"
        "blt .Lfpadd_parts_f_122\n\t"
        "mov r0, #0\n\t"
        "str r0, [r5, #4]\n\t"
        "str r1, [r5, #8]\n\t"
        "str r3, [r5, #12]\n\t"
        "b .Lfpadd_parts_f_12c\n\t"
        ".Lfpadd_parts_f_122:\n\t"
        "mov r0, #1\n\t"
        "str r0, [r5, #4]\n\t"
        "str r1, [r5, #8]\n\t"
        "neg r0, r3\n\t"
        "str r0, [r5, #12]\n\t"
        ".Lfpadd_parts_f_12c:\n\t"
        "ldr r1, [r5, #12]\n\t"
        "sub r0, r1, #1\n\t"
        "ldr r2, .Lfpadd_parts_f_14c\n\t"
        "cmp r0, r2\n\t"
        "bhi .Lfpadd_parts_f_158\n\t"
        ".Lfpadd_parts_f_136:\n\t"
        "lsl r0, r1, #1\n\t"
        "str r0, [r5, #12]\n\t"
        "ldr r1, [r5, #8]\n\t"
        "sub r1, #1\n\t"
        "str r1, [r5, #8]\n\t"
        "mov r1, r0\n\t"
        "sub r0, r1, #1\n\t"
        "cmp r0, r2\n\t"
        "bls .Lfpadd_parts_f_136\n\t"
        "b .Lfpadd_parts_f_158\n\t"
        ".hword 0x0000\n\t"
        ".Lfpadd_parts_f_14c:\n\t"
        ".word 0x3FFFFFFE\n\t"
        ".Lfpadd_parts_f_150:\n\t"
        "str r6, [r5, #4]\n\t"
        "str r1, [r5, #8]\n\t"
        "add r0, r2, r4\n\t"
        "str r0, [r5, #12]\n\t"
        ".Lfpadd_parts_f_158:\n\t"
        "mov r0, #3\n\t"
        "str r0, [r5, #0]\n\t"
        "ldr r1, [r5, #12]\n\t"
        "cmp r1, #0\n\t"
        "bge .Lfpadd_parts_f_172\n\t"
        "mov r0, #1\n\t"
        "and r0, r1\n\t"
        "lsr r1, r1, #1\n\t"
        "orr r0, r1\n\t"
        "str r0, [r5, #12]\n\t"
        "ldr r0, [r5, #8]\n\t"
        "add r0, #1\n\t"
        "str r0, [r5, #8]\n\t"
        ".Lfpadd_parts_f_172:\n\t"
        "mov r0, r5\n\t"
        ".Lfpadd_parts_f_174:\n\t"
        "pop {r3}\n\t"
        "mov r8, r3\n\t"
        "pop {r4-r7, pc}");
#else
    int aExp, bExp, apart, difference;
    unsigned int aFraction, bFraction, aSign, bSign;

    if (a->kind <= KIT_FP_QUIET_NAN) {
        return a;
    }
    if (b->kind <= KIT_FP_QUIET_NAN) {
        return b;
    }
    if (a->kind == KIT_FP_INFINITY) {
        if (b->kind == KIT_FP_INFINITY && a->sign != b->sign) {
            return (struct kit_float_parts *)&__thenan_sf;
        }
        return a;
    }
    if (b->kind == KIT_FP_INFINITY) {
        return b;
    }
    if (b->kind == KIT_FP_ZERO) {
        if (a->kind == KIT_FP_ZERO) {
            *sum = *a;
            sum->sign = a->sign & b->sign;
            return sum;
        }
        return a;
    }
    if (a->kind == KIT_FP_ZERO) {
        return b;
    }

    aExp = a->exp;
    bExp = b->exp;
    aFraction = a->fraction;
    bFraction = b->fraction;
    apart = aExp - bExp;
    if (apart < 0) {
        apart = -apart;
    }
    aSign = a->sign;
    bSign = b->sign;
    if (apart <= 31) {
        if (aExp > bExp) {
            for (apart = aExp - bExp; apart != 0; apart--) {
                bFraction = bFraction >> 1 | (bFraction & 1);
            }
            bExp = aExp;
        }
        if (bExp > aExp) {
            for (apart = bExp - aExp; apart != 0; apart--) {
                aFraction = aFraction >> 1 | (aFraction & 1);
            }
            aExp = bExp;
        }
    } else if (aExp > bExp) {
        bFraction = 0;
    } else {
        aExp = bExp;
        aFraction = 0;
    }

    if (aSign != bSign) {
        difference = aSign ? (int)(bFraction - aFraction) : (int)(aFraction - bFraction);
        sum->exp = aExp;
        if (difference >= 0) {
            sum->sign = 0;
            sum->fraction = difference;
        } else {
            sum->sign = 1;
            sum->fraction = -difference;
        }
        while (sum->fraction - 1 <= 0x3FFFFFFE) {
            sum->fraction <<= 1;
            sum->exp--;
        }
    } else {
        sum->sign = aSign;
        sum->exp = aExp;
        sum->fraction = aFraction + bFraction;
    }
    sum->kind = KIT_FP_NUMBER;
    if ((int)sum->fraction < 0) {
        sum->fraction = (sum->fraction & 1) | sum->fraction >> 1;
        sum->exp++;
    }
    return sum;
#endif
}

/** __subsf3: the float `a` less the float `b`, as `a` added to `b` with its sign turned round. */
unsigned int __subsf3(unsigned int a, unsigned int b)
{
#ifdef MATCHING
    asm(
        "push {r4, lr}\n\t"
        "sub sp, #56\n\t"
        "str r0, [sp, #48]\n\t"
        "str r1, [sp, #52]\n\t"
        "add r0, sp, #48\n\t"
        "mov r1, sp\n\t"
        "bl __unpack_f\n\t"
        "add r0, sp, #52\n\t"
        "add r4, sp, #16\n\t"
        "mov r1, r4\n\t"
        "bl __unpack_f\n\t"
        "ldr r0, [r4, #4]\n\t"
        "mov r1, #1\n\t"
        "eor r0, r1\n\t"
        "str r0, [r4, #4]\n\t"
        "add r2, sp, #32\n\t"
        "mov r0, sp\n\t"
        "mov r1, r4\n\t"
        "bl _fpadd_parts_f\n\t"
        "bl __pack_f\n\t"
        "add sp, #56\n\t"
        "pop {r4, pc}");
#else
    struct kit_float_parts aParts, bParts, sum;

    __unpack_f(&a, &aParts);
    __unpack_f(&b, &bParts);
    bParts.sign ^= 1;
    return __pack_f(_fpadd_parts_f(&aParts, &bParts, &sum));
#endif
}

/** __floatsisf: the whole number `value` as a float, its digits moved up to bit 30. */
unsigned int __floatsisf(int value)
{
#ifdef MATCHING
    asm(
        "push {lr}\n\t"
        "sub sp, #16\n\t"
        "mov r1, r0\n\t"
        "mov r0, #3\n\t"
        "str r0, [sp, #0]\n\t"
        "lsr r2, r1, #31\n\t"
        "str r2, [sp, #4]\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfloatsisf_18\n\t"
        "mov r0, #2\n\t"
        "str r0, [sp, #0]\n\t"
        "b .Lfloatsisf_50\n\t"
        ".Lfloatsisf_18:\n\t"
        "mov r0, #30\n\t"
        "str r0, [sp, #8]\n\t"
        "cmp r2, #0\n\t"
        "beq .Lfloatsisf_36\n\t"
        "mov r0, #128\n\t"
        "lsl r0, r0, #24\n\t"
        "cmp r1, r0\n\t"
        "bne .Lfloatsisf_30\n\t"
        "ldr r0, .Lfloatsisf_2c\n\t"
        "b .Lfloatsisf_56\n\t"
        ".Lfloatsisf_2c:\n\t"
        ".word 0xCF000000\n\t"
        ".Lfloatsisf_30:\n\t"
        "neg r0, r1\n\t"
        "str r0, [sp, #12]\n\t"
        "b .Lfloatsisf_38\n\t"
        ".Lfloatsisf_36:\n\t"
        "str r1, [sp, #12]\n\t"
        ".Lfloatsisf_38:\n\t"
        "ldr r2, [sp, #12]\n\t"
        "ldr r3, .Lfloatsisf_5c\n\t"
        "cmp r2, r3\n\t"
        "bhi .Lfloatsisf_50\n\t"
        "ldr r1, [sp, #8]\n\t"
        ".Lfloatsisf_42:\n\t"
        "lsl r0, r2, #1\n\t"
        "sub r1, #1\n\t"
        "mov r2, r0\n\t"
        "cmp r0, r3\n\t"
        "bls .Lfloatsisf_42\n\t"
        "str r1, [sp, #8]\n\t"
        "str r0, [sp, #12]\n\t"
        ".Lfloatsisf_50:\n\t"
        "mov r0, sp\n\t"
        "bl __pack_f\n\t"
        ".Lfloatsisf_56:\n\t"
        "add sp, #16\n\t"
        "pop {pc}\n\t"
        ".hword 0x0000\n\t"
        ".Lfloatsisf_5c:\n\t"
        ".word 0x3FFFFFFF");
#else
    struct kit_float_parts parts;

    parts.kind = KIT_FP_NUMBER;
    parts.sign = (unsigned int)value >> 31;
    parts.exp = 0;
    parts.fraction = 0;
    if (value == 0) {
        parts.kind = KIT_FP_ZERO;
    } else {
        parts.exp = 30;
        if (parts.sign) {
            // the lowest number has no positive one: its float, -2 to the 31st
            if (value == (int)0x80000000) {
                return 0xCF000000u;
            }
            parts.fraction = -value;
        } else {
            parts.fraction = value;
        }
        while (parts.fraction <= 0x3FFFFFFF) {
            parts.fraction <<= 1;
            parts.exp--;
        }
    }
    return __pack_f(&parts);
#endif
}

/** __fixsfsi: the float `value` as a whole number, its digits after the point dropped: 0 for a number that isn't one,
 *  and the largest or the lowest whole number for one too large either way. */
int __fixsfsi(unsigned int value)
{
#ifdef MATCHING
    asm(
        "push {lr}\n\t"
        "sub sp, #20\n\t"
        "str r0, [sp, #16]\n\t"
        "add r0, sp, #16\n\t"
        "mov r1, sp\n\t"
        "bl __unpack_f\n\t"
        "mov r1, #0\n\t"
        "ldr r0, [sp, #0]\n\t"
        "cmp r0, #2\n\t"
        "bne .Lfixsfsi_18\n\t"
        "mov r1, #1\n\t"
        ".Lfixsfsi_18:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfixsfsi_4a\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #1\n\t"
        "bhi .Lfixsfsi_24\n\t"
        "mov r1, #1\n\t"
        ".Lfixsfsi_24:\n\t"
        "cmp r1, #0\n\t"
        "bne .Lfixsfsi_4a\n\t"
        "mov r1, #0\n\t"
        "cmp r0, #4\n\t"
        "bne .Lfixsfsi_30\n\t"
        "mov r1, #1\n\t"
        ".Lfixsfsi_30:\n\t"
        "cmp r1, #0\n\t"
        "beq .Lfixsfsi_44\n\t"
        ".Lfixsfsi_34:\n\t"
        "ldr r0, [sp, #4]\n\t"
        "ldr r1, .Lfixsfsi_40\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfixsfsi_62\n\t"
        "add r1, #1\n\t"
        "b .Lfixsfsi_62\n\t"
        ".Lfixsfsi_40:\n\t"
        ".word 0x7FFFFFFF\n\t"
        ".Lfixsfsi_44:\n\t"
        "ldr r1, [sp, #8]\n\t"
        "cmp r1, #0\n\t"
        "bge .Lfixsfsi_4e\n\t"
        ".Lfixsfsi_4a:\n\t"
        "mov r0, #0\n\t"
        "b .Lfixsfsi_64\n\t"
        ".Lfixsfsi_4e:\n\t"
        "cmp r1, #30\n\t"
        "bgt .Lfixsfsi_34\n\t"
        "mov r0, #30\n\t"
        "sub r0, r0, r1\n\t"
        "ldr r1, [sp, #12]\n\t"
        "lsr r1, r0\n\t"
        "ldr r0, [sp, #4]\n\t"
        "cmp r0, #0\n\t"
        "beq .Lfixsfsi_62\n\t"
        "neg r1, r1\n\t"
        ".Lfixsfsi_62:\n\t"
        "mov r0, r1\n\t"
        ".Lfixsfsi_64:\n\t"
        "add sp, #20\n\t"
        "pop {pc}");
#else
    struct kit_float_parts parts;

    __unpack_f(&value, &parts);
    if (parts.kind == KIT_FP_ZERO || parts.kind <= KIT_FP_QUIET_NAN) {
        return 0;
    }
    if (parts.kind != KIT_FP_INFINITY) {
        if (parts.exp < 0) {
            return 0;
        }
        if (parts.exp <= 30) {
            unsigned int whole = parts.fraction >> (30 - parts.exp);
            return parts.sign ? -(int)whole : (int)whole;
        }
    }
    return parts.sign ? (int)0x80000000 : 0x7FFFFFFF;
#endif
}

/** __lshrdi3: a number of 64 bits, given in two words, the low one first, moved `shift` bits down, with zeros coming in at the top. */
unsigned long long __lshrdi3(unsigned int low, unsigned int high, int shift)
{
#ifdef MATCHING
    asm(
        "push {r4-r6, lr}\n\t"
        "mov r6, r1\n\t"
        "mov r5, r0\n\t"
        "cmp r2, #0\n\t"
        "beq .Llshrdi3_30\n\t"
        "mov r0, #32\n\t"
        "sub r0, r0, r2\n\t"
        "cmp r0, #0\n\t"
        "bgt .Llshrdi3_1c\n\t"
        "mov r4, #0\n\t"
        "neg r0, r0\n\t"
        "mov r3, r6\n\t"
        "lsr r3, r0\n\t"
        "b .Llshrdi3_2c\n\t"
        ".Llshrdi3_1c:\n\t"
        "mov r1, r6\n\t"
        "lsl r1, r0\n\t"
        "mov r4, r6\n\t"
        "lsr r4, r2\n\t"
        "mov r0, r5\n\t"
        "lsr r0, r2\n\t"
        "mov r3, r0\n\t"
        "orr r3, r1\n\t"
        ".Llshrdi3_2c:\n\t"
        "mov r1, r4\n\t"
        "mov r0, r3\n\t"
        ".Llshrdi3_30:\n\t"
        "pop {r4-r6, pc}");
#else
    int left = (int)(32u - (unsigned int)shift);
    // the console's processor takes a shift from its lowest 8 bits, and one past 31 leaves nothing
    unsigned int down = (unsigned int)shift & 0xFF, up = (unsigned int)left & 0xFF, past = (0u - (unsigned int)left) & 0xFF;

    if (shift == 0) {
        return (unsigned long long)high << 32 | low;
    }
    if (left <= 0) {
        return past > 31 ? 0 : high >> past;
    }
    return (unsigned long long)(down > 31 ? 0 : high >> down) << 32 |
           ((down > 31 ? 0 : low >> down) | (up > 31 ? 0 : high << up));
#endif
}

/** __muldi3: the lowest 64 bits of the product of two numbers of 64, each given in two words, the low one
 *  first, from the products of their halves. */
unsigned long long __muldi3(unsigned int aLow, unsigned int aHigh, unsigned int bLow, unsigned int bHigh)
{
#ifdef MATCHING
    asm(
        "push {r4-r7, lr}\n\t"
        "sub sp, #16\n\t"
        "str r0, [sp, #0]\n\t"
        "str r1, [sp, #4]\n\t"
        "str r2, [sp, #8]\n\t"
        "str r3, [sp, #12]\n\t"
        "ldr r3, [sp, #0]\n\t"
        "ldr r0, .Lmuldi3_6c\n\t"
        "mov r12, r0\n\t"
        "mov r2, r3\n\t"
        "and r2, r0\n\t"
        "lsr r3, r3, #16\n\t"
        "ldr r1, [sp, #8]\n\t"
        "mov r0, r1\n\t"
        "mov r4, r12\n\t"
        "and r0, r4\n\t"
        "lsr r1, r1, #16\n\t"
        "mov r5, r2\n\t"
        "mul r5, r0\n\t"
        "mov r4, r2\n\t"
        "mul r4, r1\n\t"
        "mov r2, r3\n\t"
        "mul r2, r0\n\t"
        "mul r3, r1\n\t"
        "lsr r0, r5, #16\n\t"
        "add r4, r4, r0\n\t"
        "add r4, r4, r2\n\t"
        "cmp r4, r2\n\t"
        "bcs .Lmuldi3_40\n\t"
        "mov r0, #128\n\t"
        "lsl r0, r0, #9\n\t"
        "add r3, r3, r0\n\t"
        ".Lmuldi3_40:\n\t"
        "lsr r0, r4, #16\n\t"
        "add r7, r3, r0\n\t"
        "mov r1, r12\n\t"
        "and r4, r1\n\t"
        "lsl r0, r4, #16\n\t"
        "and r5, r1\n\t"
        "mov r6, r0\n\t"
        "orr r6, r5\n\t"
        "mov r1, r7\n\t"
        "mov r0, r6\n\t"
        "ldr r3, [sp, #0]\n\t"
        "ldr r4, [sp, #12]\n\t"
        "mov r2, r3\n\t"
        "mul r2, r4\n\t"
        "ldr r5, [sp, #4]\n\t"
        "ldr r4, [sp, #8]\n\t"
        "mov r3, r5\n\t"
        "mul r3, r4\n\t"
        "add r2, r2, r3\n\t"
        "add r1, r7, r2\n\t"
        "add sp, #16\n\t"
        "pop {r4-r7, pc}\n\t"
        ".Lmuldi3_6c:\n\t"
        ".word 0x0000FFFF");
#else
    unsigned int least = (aLow & 0xFFFF) * (bLow & 0xFFFF);
    unsigned int middle = (aLow & 0xFFFF) * (bLow >> 16) + (least >> 16);
    unsigned int other = (aLow >> 16) * (bLow & 0xFFFF);
    unsigned int high = (aLow >> 16) * (bLow >> 16);

    middle += other;
    if (middle < other) {
        high += 0x10000;
    }
    high += (middle >> 16) + aLow * bHigh + aHigh * bLow;
    return (unsigned long long)high << 32 | (middle << 16 | (least & 0xFFFF));
#endif
}
