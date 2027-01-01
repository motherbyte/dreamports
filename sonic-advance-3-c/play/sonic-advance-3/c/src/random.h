// The game's random numbers.
#ifndef RANDOM_H
#define RANDOM_H
#include "console.h"

u16 Random(void);
void SeedRng(u32 previous, u32 value);

// The seed shuffled by four numbers of its own. The original starts from three variables it never set, so from
// whatever r4, r5 and r6 held when its function was called, and so does this.
#ifdef MATCHING
#define RNG_LEFT_IN(reg)
#else
#include "stack.h"
#include "time.h"
#define RNG_LEFT_IN(reg) = (u32)gba_stack_asm_caller(reg)
#endif
// Its code is the same wherever it is: `from` is where its run starts, and `call` its first call of Random.
#ifdef MATCHING
#define SHUFFLE_TIME(from, to, next)
#else
#define SHUFFLE_TIME(from, to, next) TIME(from, to, next)
#endif
#define SHUFFLE_RNG_SEED(from, call)                         \
  ({                                                         \
    u32 rand1 RNG_LEFT_IN(4);                                \
    u32 rand2 RNG_LEFT_IN(5);                                \
    u32 rand3 RNG_LEFT_IN(6);                                \
    SHUFFLE_TIME((from), (call) + 0x02, 0x080854DD);         \
    rand1 ^= (Random() << 16);                               \
    SHUFFLE_TIME((call) + 0x04, (call) + 0x0A, 0x080854DD);  \
    rand1 ^= Random();                                       \
    SHUFFLE_TIME((call) + 0x0C, (call) + 0x1A, 0x08085501);  \
    rand3 ^= rand1;                                          \
    SeedRng(rand2, rand3);                                   \
    SHUFFLE_TIME((call) + 0x1C, (call) + 0x1E, 0x080854DD);  \
    rand1 ^= (Random() << 16);                               \
    SHUFFLE_TIME((call) + 0x20, (call) + 0x26, 0x080854DD);  \
    rand1 ^= Random();                                       \
    SHUFFLE_TIME((call) + 0x28, (call) + 0x36, 0x08085501);  \
    rand2 ^= rand1;                                          \
    SeedRng(rand2, rand3);                                   \
  })

#endif
