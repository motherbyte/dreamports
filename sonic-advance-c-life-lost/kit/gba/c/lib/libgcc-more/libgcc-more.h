// What the compiler's helpers in libgcc-more.c share: a number taken apart, how a double comes in two registers, the
// helpers of gba/libgcc they call, and the steps they have in common, which the compiler writes into each.
#ifndef LIBGCC_MORE_H
#define LIBGCC_MORE_H

/** What kind of number a decimal one taken apart is, as gba/libgcc has it. */
enum { FP_SIGNALING_NAN, FP_QUIET_NAN, FP_ZERO, FP_NUMBER, FP_INFINITY };

// 53 digits and 8 bits under them, in two words of the console's memory, wherever a word goes
#ifdef MATCHING
typedef unsigned long long kit_digits;
#else
typedef unsigned long long kit_digits __attribute__((aligned(4)));
#endif

/** A double taken apart: its kind, its sign, its power of two, and its digits with the top one at bit 60. */
struct kit_double_parts {
    unsigned int kind;
    unsigned int sign;
    int exp;
    kit_digits fraction;
};

/** A float taken apart: its kind, its sign, its power of two, and its digits with the top one at bit 30. */
struct kit_float_parts {
    unsigned int kind;
    unsigned int sign;
    int exp;
    unsigned int fraction;
};

// A double comes in two registers and goes back in two, its high word first, and a number of 64 bits in two, its low
// word first. The functions take the two words, as the function check gives them, and the console's compiler gives the
// original's bytes only for the one value: for it, each takes that instead.
#ifdef MATCHING
#define __adddf3(aHigh, aLow, bHigh, bLow) (__adddf3)(double a, double b)
#define __subdf3(aHigh, aLow, bHigh, bLow) (__subdf3)(double a, double b)
#define __divdf3(aHigh, aLow, bHigh, bLow) (__divdf3)(double a, double b)
#define __cmpdf2(aHigh, aLow, bHigh, bLow) (__cmpdf2)(double a, double b)
#define __eqdf2(aHigh, aLow, bHigh, bLow) (__eqdf2)(double a, double b)
#define __nedf2(aHigh, aLow, bHigh, bLow) (__nedf2)(double a, double b)
#define __gedf2(aHigh, aLow, bHigh, bLow) (__gedf2)(double a, double b)
#define __ltdf2(aHigh, aLow, bHigh, bLow) (__ltdf2)(double a, double b)
#define __ledf2(aHigh, aLow, bHigh, bLow) (__ledf2)(double a, double b)
#define __negdf2(aHigh, aLow) (__negdf2)(double a)
#define __truncdfsf2(aHigh, aLow) (__truncdfsf2)(double a)
#define __make_dp(kindWord, signWord, expWord, low, high) \
    (__make_dp)(unsigned int kind, unsigned int sign, int exp, unsigned long long fraction)
#define __negdi2(uLow, uHigh) (__negdi2)(unsigned long long u)
#define TAKE_APART(name, parts) __unpack_d((const unsigned int *)&name, parts)
#define TAKE_WHOLE(name, whole) ((whole).both = name)
#else
#define TAKE_APART(name, parts)     \
    do {                            \
        unsigned int words[2];      \
        words[0] = name##High;      \
        words[1] = name##Low;       \
        __unpack_d(words, (parts)); \
    } while (0)
#define TAKE_WHOLE(name, whole) ((whole).word.low = name##Low, (whole).word.high = (int)name##High)
#endif

/** A number of 64 bits and its two words. */
union kit_whole {
    unsigned long long both;
    struct {
        unsigned int low;
        int high;
    } word;
};

unsigned long long __pack_d(const struct kit_double_parts *parts);
void __unpack_d(const unsigned int *words, struct kit_double_parts *parts);
int __fpcmp_parts_d(const struct kit_double_parts *a, const struct kit_double_parts *b);
unsigned int __pack_f(const struct kit_float_parts *parts);
void __unpack_f(const unsigned int *word, struct kit_float_parts *parts);
struct kit_float_parts *_fpadd_parts_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                       struct kit_float_parts *sum);
int __fpcmp_parts_f(const struct kit_float_parts *a, const struct kit_float_parts *b);
struct kit_double_parts *_fpadd_parts_d(struct kit_double_parts *a, struct kit_double_parts *b,
                                        struct kit_double_parts *sum);
unsigned long long __make_dp(unsigned int kind, unsigned int sign, int exp, unsigned int low, unsigned int high);
#ifdef MATCHING
#define MAKE_DOUBLE(kind, sign, exp, fraction) (__make_dp)(kind, sign, exp, fraction)
#else
#define MAKE_DOUBLE(kind, sign, exp, fraction) \
    __make_dp(kind, sign, exp, (unsigned int)(fraction), (unsigned int)((fraction) >> 32))
#endif
unsigned int __make_fp(unsigned int kind, unsigned int sign, int exp, unsigned int fraction);

/** The double, and the float, that isn't a number: the game keeps each in its own memory. */
extern const struct kit_double_parts __thenan_df;
extern const struct kit_float_parts __thenan_sf;

static __inline__ int is_nan_d(const struct kit_double_parts *x) { return x->kind == FP_SIGNALING_NAN || x->kind == FP_QUIET_NAN; }
static __inline__ int is_infinity_d(const struct kit_double_parts *x) { return x->kind == FP_INFINITY; }
static __inline__ int is_zero_d(const struct kit_double_parts *x) { return x->kind == FP_ZERO; }
static __inline__ int is_nan_f(const struct kit_float_parts *x) { return x->kind == FP_SIGNALING_NAN || x->kind == FP_QUIET_NAN; }
static __inline__ int is_infinity_f(const struct kit_float_parts *x) { return x->kind == FP_INFINITY; }
static __inline__ int is_zero_f(const struct kit_float_parts *x) { return x->kind == FP_ZERO; }

// the quotient of two numbers taken apart, left in the first: its digits found one at a time from the top, and rounded
// to the nearest, a tie to the even one unless something is left over
static __inline__ struct kit_double_parts *divide_d(struct kit_double_parts *a, struct kit_double_parts *b)
{
    unsigned long long bit, left, by, quotient;

    if (is_nan_d(a)) {
        return a;
    }
    if (is_nan_d(b)) {
        return b;
    }
    a->sign = a->sign ^ b->sign;
    if (is_infinity_d(a) || is_zero_d(a)) {
        if (a->kind == b->kind) {
            return (struct kit_double_parts *)&__thenan_df;
        }
        return a;
    }
    if (is_infinity_d(b)) {
        a->fraction = 0;
        a->exp = 0;
        return a;
    }
    if (is_zero_d(b)) {
        a->kind = FP_INFINITY;
        return a;
    }

    a->exp = a->exp - b->exp;
    left = a->fraction;
    by = b->fraction;
    if (left < by) {
        left *= 2;
        a->exp--;
    }
    bit = 1ull << 60;
    quotient = 0;
    while (bit) {
        if (left >= by) {
            quotient |= bit;
            left -= by;
        }
        bit >>= 1;
        left *= 2;
    }
    if ((quotient & 0xFF) == 0x80) {
        if (quotient & 0x100 || left) {
            quotient += 0x80;
        }
    }
    a->fraction = quotient;
    return a;
}

// the product of two numbers taken apart: the digits' whole product, of 64 bits, moved until its top one is in place,
// and rounded to the nearest, a tie to the even one unless something is left under it
static __inline__ struct kit_float_parts *multiply_f(struct kit_float_parts *a, struct kit_float_parts *b,
                                                     struct kit_float_parts *product)
{
    unsigned int low, high;

    if (is_nan_f(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (is_nan_f(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }
    if (is_infinity_f(a)) {
        if (is_zero_f(b)) {
            return (struct kit_float_parts *)&__thenan_sf;
        }
        a->sign = a->sign != b->sign;
        return a;
    }
    if (is_infinity_f(b)) {
        if (is_zero_f(a)) {
            return (struct kit_float_parts *)&__thenan_sf;
        }
        b->sign = a->sign != b->sign;
        return b;
    }
    if (is_zero_f(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (is_zero_f(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }

    {
        unsigned long long whole = (unsigned long long)a->fraction * (unsigned long long)b->fraction;
        high = whole >> 32;
        low = whole;
    }
    product->exp = a->exp + b->exp;
    product->sign = a->sign != b->sign;
    product->exp += 2;
    while (high >= 0x80000000u) {
        product->exp++;
        if (high & 1) {
            low >>= 1;
            low |= 0x80000000u;
        }
        high >>= 1;
    }
    while (high < 0x40000000u) {
        product->exp--;
        high <<= 1;
        if (low & 0x80000000u) {
            high |= 1;
        }
        low <<= 1;
    }
    if ((high & 0x7F) == 0x40) {
        if (high & 0x80 || low) {
            high += 0x40;
        }
    }
    product->fraction = high;
    product->kind = FP_NUMBER;
    return product;
}

/** The quotient of two floats taken apart, left in the first, as divide_d has two doubles'. */
static __inline__ struct kit_float_parts *divide_f(struct kit_float_parts *a, struct kit_float_parts *b)
{
    unsigned int bit, left, by, quotient;

    if (is_nan_f(a)) {
        return a;
    }
    if (is_nan_f(b)) {
        return b;
    }
    a->sign = a->sign ^ b->sign;
    if (is_infinity_f(a) || is_zero_f(a)) {
        if (a->kind == b->kind) {
            return (struct kit_float_parts *)&__thenan_sf;
        }
        return a;
    }
    if (is_infinity_f(b)) {
        a->fraction = 0;
        a->exp = 0;
        return a;
    }
    if (is_zero_f(b)) {
        a->kind = FP_INFINITY;
        return a;
    }

    a->exp = a->exp - b->exp;
    left = a->fraction;
    by = b->fraction;
    if (left < by) {
        left *= 2;
        a->exp--;
    }
    bit = 0x40000000;
    quotient = 0;
    while (bit) {
        if (left >= by) {
            quotient |= bit;
            left -= by;
        }
        bit >>= 1;
        left *= 2;
    }
    if ((quotient & 0x7F) == 0x40) {
        if (quotient & 0x80 || left) {
            quotient += 0x40;
        }
    }
    a->fraction = quotient;
    return a;
}

#endif
