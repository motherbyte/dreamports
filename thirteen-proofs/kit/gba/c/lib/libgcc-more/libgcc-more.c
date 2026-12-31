// The rest of the console's compiler's helpers for floats and doubles, beside gba/libgcc's, which has the ones they
// call: sums, products, quotients, comparisons and signs turned round, and a double made of a float and back. Each is
// plain C, which the compiler gives the original's bytes back from (match), written by hand from the console's
// instructions as npm run dp -- read prints them.
//
// In a Dreamport the processor does this work itself, so the C a game is written in calls none of these by name: a
// twin here is the routine's work, for the function check (twin).

#include "libgcc-more.h"

/** Digits moved down a bit, the one lost kept in the lowest. */
#define DOWN_A_BIT(digits) ((digits) = ((digits) & 1) | ((digits) >> 1))

/**
 * _fpadd_parts_d: the sum of two doubles taken apart, as _fpadd_parts_f adds two floats. A number that isn't one or an
 * infinity is the sum as it is, two infinities of opposite signs aren't a number, and a zero leaves the other.
 * Otherwise the smaller's digits are moved down to the larger's power a bit at a time, any bit lost kept in the lowest,
 * or dropped when they're more than 63 apart, and the sum's digits are put in `sum`, moved up to the top after a
 * difference, or down a bit if they carried.
 */
struct kit_double_parts *_fpadd_parts_d(struct kit_double_parts *a, struct kit_double_parts *b,
                                        struct kit_double_parts *sum)
{
    long long difference;
    int aExp, bExp, apart;
    unsigned long long aFraction, bFraction;

    if (is_nan_d(a)) {
        return a;
    }
    if (is_nan_d(b)) {
        return b;
    }
    if (is_infinity_d(a)) {
        if (is_infinity_d(b) && a->sign != b->sign) {
            return (struct kit_double_parts *)&__thenan_df;
        }
        return a;
    }
    if (is_infinity_d(b)) {
        return b;
    }
    if (is_zero_d(b)) {
        if (is_zero_d(a)) {
            *sum = *a;
            sum->sign = a->sign & b->sign;
            return sum;
        }
        return a;
    }
    if (is_zero_d(a)) {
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
    if (apart < 64) {
        while (aExp > bExp) {
            bExp++;
            DOWN_A_BIT(bFraction);
        }
        while (bExp > aExp) {
            aExp++;
            DOWN_A_BIT(aFraction);
        }
    } else {
        if (aExp > bExp) {
            bExp = aExp;
            bFraction = 0;
        } else {
            aExp = bExp;
            aFraction = 0;
        }
    }

    if (a->sign != b->sign) {
        if (a->sign) {
            difference = -aFraction + bFraction;
        } else {
            difference = aFraction - bFraction;
        }
        if (difference >= 0) {
            sum->sign = 0;
            sum->exp = aExp;
            sum->fraction = difference;
        } else {
            sum->sign = 1;
            sum->exp = aExp;
            sum->fraction = -difference;
        }
        while (sum->fraction < 1ull << 60 && sum->fraction) {
            sum->fraction <<= 1;
            sum->exp--;
        }
    } else {
        sum->sign = a->sign;
        sum->exp = aExp;
        sum->fraction = aFraction + bFraction;
    }
    sum->kind = FP_NUMBER;
    if (sum->fraction >= 1ull << 61) {
        DOWN_A_BIT(sum->fraction);
        sum->exp++;
    }
    return sum;
}

/** __adddf3: the double `a` and the double `b` together. */
unsigned long long __adddf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    struct kit_double_parts aParts, bParts, sum, *result;

    TAKE_APART(a, &aParts);
    TAKE_APART(b, &bParts);
    result = _fpadd_parts_d(&aParts, &bParts, &sum);
    return __pack_d(result);
}

/** __subdf3: the double `a` less the double `b`, as `a` added to `b` with its sign turned round. */
unsigned long long __subdf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    struct kit_double_parts aParts, bParts, sum, *result;

    TAKE_APART(a, &aParts);
    TAKE_APART(b, &bParts);
    bParts.sign ^= 1;
    result = _fpadd_parts_d(&aParts, &bParts, &sum);
    return __pack_d(result);
}

/** __divdf3: the double `a` divided by the double `b`. */
unsigned long long __divdf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    struct kit_double_parts aParts, bParts, *result;

    TAKE_APART(a, &aParts);
    TAKE_APART(b, &bParts);
    result = divide_d(&aParts, &bParts);
    return __pack_d(result);
}

/** __cmpdf2: 0 when two doubles are equal, 1 when `a` is larger or either isn't a number, and -1 when it's smaller. */
int __cmpdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    struct kit_double_parts aParts, bParts;

    TAKE_APART(a, &aParts);
    TAKE_APART(b, &bParts);
    return __fpcmp_parts_d(&aParts, &bParts);
}

// a comparison of two doubles, or `none` when either isn't a number
#define COMPARE_D(none)                                \
    struct kit_double_parts aParts, bParts;            \
                                                       \
    TAKE_APART(a, &aParts);                            \
    TAKE_APART(b, &bParts);                            \
    if (is_nan_d(&aParts) || is_nan_d(&bParts)) {      \
        return none;                                   \
    }                                                  \
    return __fpcmp_parts_d(&aParts, &bParts)

/** __eqdf2: 0 when two doubles are equal. */
int __eqdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    COMPARE_D(1);
}

/** __nedf2: anything but 0 when two doubles differ. */
int __nedf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    COMPARE_D(1);
}

/** __gedf2: 0 or above when the double `a` is `b` or larger, and -1 when either isn't a number. */
int __gedf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    COMPARE_D(-1);
}

/** __ltdf2: under 0 when the double `a` is smaller than `b`, and 1 when either isn't a number. */
int __ltdf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    COMPARE_D(1);
}

/** __ledf2: 0 or under when the double `a` is `b` or smaller, and 1 when either isn't a number. */
int __ledf2(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow)
{
    COMPARE_D(1);
}

/** __negdf2: the double `a` with its sign turned round. */
unsigned long long __negdf2(unsigned int aHigh, unsigned int aLow)
{
    struct kit_double_parts parts;

    TAKE_APART(a, &parts);
    parts.sign = !parts.sign;
    return __pack_d(&parts);
}

/** __make_dp: a double made of its parts, each given by itself. */
unsigned long long __make_dp(unsigned int kind, unsigned int sign, int exp, unsigned int low, unsigned int high)
{
    struct kit_double_parts parts;
#ifndef MATCHING
    unsigned long long fraction = (unsigned long long)high << 32 | low;
#endif

    parts.kind = kind;
    parts.sign = sign;
    parts.exp = exp;
    parts.fraction = fraction;
    return __pack_d(&parts);
}

/** __truncdfsf2: the double `a` as a float, the digits a float has no room for kept as one bit, for its rounding. */
unsigned int __truncdfsf2(unsigned int aHigh, unsigned int aLow)
{
    struct kit_double_parts parts;
    unsigned int fraction;

    TAKE_APART(a, &parts);
    fraction = parts.fraction >> 30;
    if (parts.fraction & ((1ull << 30) - 1)) {
        fraction |= 1;
    }
    return __make_fp(parts.kind, parts.sign, parts.exp, fraction);
}

/** __addsf3: the float `a` and the float `b` together. */
unsigned int __addsf3(unsigned int a, unsigned int b)
{
    struct kit_float_parts aParts, bParts, sum, *result;

    __unpack_f(&a, &aParts);
    __unpack_f(&b, &bParts);
    result = _fpadd_parts_f(&aParts, &bParts, &sum);
    return __pack_f(result);
}

/** __mulsf3: the float `a` times the float `b`. */
unsigned int __mulsf3(unsigned int a, unsigned int b)
{
    struct kit_float_parts aParts, bParts, product, *result;

    __unpack_f(&a, &aParts);
    __unpack_f(&b, &bParts);
    result = multiply_f(&aParts, &bParts, &product);
    return __pack_f(result);
}

/** __divsf3: the float `a` divided by the float `b`. */
unsigned int __divsf3(unsigned int a, unsigned int b)
{
    struct kit_float_parts aParts, bParts, *result;

    __unpack_f(&a, &aParts);
    __unpack_f(&b, &bParts);
    result = divide_f(&aParts, &bParts);
    return __pack_f(result);
}

/** __cmpsf2: 0 when two floats are equal, 1 when `a` is larger or either isn't a number, and -1 when it's smaller. */
int __cmpsf2(unsigned int a, unsigned int b)
{
    struct kit_float_parts aParts, bParts;

    __unpack_f(&a, &aParts);
    __unpack_f(&b, &bParts);
    return __fpcmp_parts_f(&aParts, &bParts);
}

// a comparison of two floats, or `none` when either isn't a number
#define COMPARE_F(none)                                \
    struct kit_float_parts aParts, bParts;             \
                                                       \
    __unpack_f(&a, &aParts);                           \
    __unpack_f(&b, &bParts);                           \
    if (is_nan_f(&aParts) || is_nan_f(&bParts)) {      \
        return none;                                   \
    }                                                  \
    return __fpcmp_parts_f(&aParts, &bParts)

/** __eqsf2: 0 when two floats are equal. */
int __eqsf2(unsigned int a, unsigned int b)
{
    COMPARE_F(1);
}

/** __nesf2: anything but 0 when two floats differ. */
int __nesf2(unsigned int a, unsigned int b)
{
    COMPARE_F(1);
}

/** __gtsf2: above 0 when the float `a` is larger than `b`, and -1 when either isn't a number. */
int __gtsf2(unsigned int a, unsigned int b)
{
    COMPARE_F(-1);
}

/** __gesf2: 0 or above when the float `a` is `b` or larger, and -1 when either isn't a number. */
int __gesf2(unsigned int a, unsigned int b)
{
    COMPARE_F(-1);
}

/** __lesf2: 0 or under when the float `a` is `b` or smaller, and 1 when either isn't a number. */
int __lesf2(unsigned int a, unsigned int b)
{
    COMPARE_F(1);
}

/** __negsf2: the float `a` with its sign turned round. */
unsigned int __negsf2(unsigned int a)
{
    struct kit_float_parts parts;

    __unpack_f(&a, &parts);
    parts.sign = !parts.sign;
    return __pack_f(&parts);
}

/** __make_fp: a float made of its parts, each given by itself. */
unsigned int __make_fp(unsigned int kind, unsigned int sign, int exp, unsigned int fraction)
{
    struct kit_float_parts parts;

    parts.kind = kind;
    parts.sign = sign;
    parts.exp = exp;
    parts.fraction = fraction;
    return __pack_f(&parts);
}

/** __extendsfdf2: the float `a` as a double. */
unsigned long long __extendsfdf2(unsigned int a)
{
    struct kit_float_parts parts;

    __unpack_f(&a, &parts);
    return MAKE_DOUBLE(parts.kind, parts.sign, parts.exp, (unsigned long long)parts.fraction << 30);
}

/** __negdi2: a number of 64 bits with its sign turned round, given in two words, the low one first. */
unsigned long long __negdi2(unsigned int uLow, unsigned int uHigh)
{
    union kit_whole from, turned;

    TAKE_WHOLE(u, from);
    turned.word.low = -from.word.low;
    turned.word.high = -from.word.high - (turned.word.low > 0);
    return turned.both;
}
