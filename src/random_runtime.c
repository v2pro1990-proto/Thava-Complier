/* Shared freestanding native implementation of rand() and randint(). */
typedef unsigned long long U64;
typedef long long I64;

#if defined(__x86_64__)
#define RNG_CALL __attribute__((ms_abi))
typedef int (RNG_CALL *Entropy)(void *, void *, unsigned, unsigned);
enum { rng_open = 257, rng_read = 0, rng_close = 3 };
#elif defined(__i386__)
#define RNG_CALL
typedef int (__attribute__((stdcall)) *Entropy)(void *, void *, unsigned, unsigned);
enum { rng_open = 5, rng_read = 3, rng_close = 6 };
#else
#define RNG_CALL
typedef int (*Entropy)(void *, void *, unsigned, unsigned);
enum { rng_open = 56, rng_read = 63, rng_close = 57 };
#endif

static long rng_syscall(long number, long a, long b, long c) {
    long result;
#if defined(__x86_64__)
    __asm__ volatile("syscall" : "=a"(result) : "a"(number), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
#elif defined(__i386__)
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a), "c"(b), "d"(c) : "memory");
#else
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x8 __asm__("x8") = number;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    result = x0;
#endif
    return result;
}

static int rng_entropy(U64 *value, Entropy entropy) {
    if (entropy) return entropy(0, value, sizeof(*value), 2) == 0;

    long fd;
    do {
#if defined(__i386__)
        fd = rng_syscall(rng_open, (long)"/dev/urandom", 0, 0);
#else
        fd = rng_syscall(rng_open, -100, (long)"/dev/urandom", 0);
#endif
    } while (fd == -4);
    if (fd < 0) return 0;

    unsigned count = 0;
    while (count < sizeof(*value)) {
        const long n = rng_syscall(rng_read, fd, (long)((char *)value + count), sizeof(*value) - count);
        if (n == -4) continue;
        if (n <= 0) break;
        count += (unsigned)n;
    }
    rng_syscall(rng_close, fd, 0, 0);
    return count == sizeof(*value);
}

static U64 rng_seed(const void *state, Entropy entropy) {
    U64 seed = 0;
    if (rng_entropy(&seed, entropy)) return seed;

    // Retain a usable PRNG if the platform entropy source is unavailable.
#if defined(__x86_64__) || defined(__i386__)
    unsigned low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    seed ^= ((U64)high << 32) | low;
#else
    if (!entropy) {
        long timestamp[2];
        if (rng_syscall(113, 1, (long)timestamp, 0) == 0)
            seed ^= (U64)timestamp[0] * 1000000000ULL + (U64)timestamp[1];
    }
#endif
    return seed ^ (U64)(unsigned long)state;
}

/* SplitMix64's transition and output permutation. */
static U64 rng_next(U64 *state, Entropy entropy) {
    if (!state[1]) {
        state[0] = rng_seed(state, entropy);
        state[1] = 1;
    }
    U64 x = (state[0] += 0x9e3779b97f4a7c15ULL);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

static U64 rng_mod(U64 value, U64 divisor) {
#if defined(__i386__)
    if (value < divisor) return value;
    U64 bit = divisor;
    while (bit <= (value >> 1)) bit <<= 1;
    do {
        if (value >= bit) value -= bit;
        bit >>= 1;
    } while (bit >= divisor);
    return value;
#else
    return value % divisor;
#endif
}

U64 RNG_CALL thava_rng_int(U64 *state, Entropy entropy, I64 first, I64 last) {
    if (first > last) {
        const I64 swap = first;
        first = last;
        last = swap;
    }
    const U64 width = (U64)last - (U64)first + 1;
    if (!width) return rng_next(state, entropy); // All 2^64 signed bit patterns.
    const U64 threshold = rng_mod(0 - width, width);
    U64 sample;
    do { sample = rng_next(state, entropy); } while (sample < threshold);
    return (U64)first + rng_mod(sample, width);
}

typedef union { double real; U64 bits; } RngFloat;

U64 RNG_CALL thava_rng_real(U64 *state, Entropy entropy, U64 first, U64 last) {
    const RngFloat a = {.bits = first}, b = {.bits = last};
    const double unit = (I64)(rng_next(state, entropy) >> 11) * 0x1p-53;
    const RngFloat result = {.real = a.real * (1.0 - unit) + b.real * unit};
    return result.bits;
}


// Write the result only after a complete, accepted sample from the OS.
int RNG_CALL thava_rng_secure(U64 *result, Entropy entropy, I64 first, I64 last) {
    if (first > last) {
        const I64 swap = first;
        first = last;
        last = swap;
    }
    const U64 width = (U64)last - (U64)first + 1;
    const U64 threshold = width ? rng_mod(0 - width, width) : 0;
    U64 sample;
    do {
        if (!rng_entropy(&sample, entropy)) return 0;
    } while (sample < threshold);
    *result = width ? (U64)first + rng_mod(sample, width) : sample;
    return 1;
}
