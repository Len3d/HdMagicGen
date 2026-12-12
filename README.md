# Time to show off some genuinely useless tricks: [High-Performance Optimization] Halton Sequence Digit Expansion - From Loop Division to Magic-Number Branchless Implementation (Full Post-Mortem + Ready-to-Compile Source)

> Tags: #Cpp #PerformanceOptimization #MagicNumberDivision #HackersDelight #HaltonSequence #QuasiMonteCarlo

## 1. Preface: What Is the Sigma Digit Expansion?

In **Halton low-discrepancy sequences** and **quasi-Monte Carlo sampling**, there is a core primitive: converting a decimal unsigned integer into its fractional expansion in a given base.

The formula is defined as follows (base `b`, input integer `u`):

$$
\sigma_b(u)=\sum_{k=1}^{n}\frac{d_k}{b^k}
$$

where `d_k` is the k-th low-order digit of `u` in base `b`.

The naive implementation is straightforward: **loop over modulo, integer division, and accumulate fractional weights**.

But when generating Halton samples in bulk, or in real-time rendering and large-scale numeric simulation, **loops plus hardware division** become a major bottleneck:

- Division is the slowest arithmetic instruction on a CPU
- Loop branches incur branch-prediction misses
- The iteration count is not fixed, so the pipeline cannot be optimized reliably

This article documents the full optimization journey - **from the naive loop implementation, to magic-number division, to a fixed-round branchless expansion, to the error/performance trade-off and final tuning** - including the painful pitfalls, a complete compilable project, measured performance data, and engineering conclusions.

## 2. Performance Bottlenecks of the Original Implementation

### 2.1 Baseline Native Code

The traditional Sigma function relies on a `while` loop that repeatedly divides and takes the remainder against base `b`:

1. Each iteration: `u / b` and `u % b`
2. Multiply the remainder by the digit weight and accumulate
3. Replace the input with the quotient, until the input reaches 0

This implementation is **mathematically exact**, but it has two fatal engineering problems:

1. **Dynamic iteration count**: larger values have more digits, so the loop runs longer and performance is unstable
2. **Hardware division is very slow**: integer division latency is more than 10x that of multiplication

### 2.2 Core Optimization Strategy

This optimization uses the industry-standard approach, in two steps:

1. **Step 1: replace native division/modulo with magic numbers (Hacker's Delight fast unsigned division)**
2. **Step 2: fully unroll a fixed maximum number of rounds, eliminating branches and loops entirely**

## 3. How the Core Optimizations Work

### 3.1 Fast Division with Magic Numbers

A CPU only has fast multiply and shift instructions; division has no fast hardware path.

The classic Hacker's Delight algorithm proves that **for any unsigned integer division `u/d`, you can precompute a magic number plus a shift `s`, and reproduce the exact quotient with multiplication and shifts**.

> Note: the formula variant differs per divisor - there is no single template that works for every divisor.

The remainder is recovered quickly as `r = u - q*d`.

For the three bases used in this article:

- b=3: magic=`0xAAAAAAAB`, s=1 (exact over the whole domain)
- b=5: magic=`0xCCCCCCCD`, s=2 (exact over the whole domain)
- b=7: special case! Requires **multiply + carry correction + shrxi (shift-right-with-carry)**; a plain magic number does not work over the whole domain (the biggest pitfall in this article)

### 3.2 Fixed-Round Branchless Expansion

Maximum digit counts for a `uint32_t` value in different bases:

- b=7: 12 digits max (exactly 12 rounds covers everything)
- b=5: 14 digits max
- b=3: 21 digits max

In theory you must expand to the maximum digit count to be 100% mathematically exact.

In engineering we make a **precision/performance trade-off**:

> Always expand exactly 12 rounds, truncating the extremely small high-order terms.

The weight at those positions is `1/b^13` and smaller, i.e. a negligible value. Measured result: **the global error stays within 1e-5**, which fully satisfies the precision requirements of Halton sequences, graphics sampling and numeric simulation.

The payoff is huge: **loops gone, branch prediction gone, a completely stable code pipeline**.

> Warning: 12 rounds is an engineering approximation, not lossless mathematical equivalence. If your workload needs strict exactness, b3 needs 21 rounds and b5 needs 14 rounds.

## 4. Post-Mortem: Wrong Code, Symptoms, Root Cause, Fix

Magic-number division is a classic source of bugs in high-performance code. Many snippets online paste only the magic number without the matching formula variant. This project hit 4 hard bugs.

### Pitfall 1: Mixing a magic number with the wrong formula

Wrong assumption: once you have the magic number you can blindly apply `product>>32; q=hi>>s`.
The magic `0x92492493 s=3` **does not fit the simple "take high 32 bits, then shift" template**.

```
// Wrong divmod7 version
static inline void divmod7(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0x92492493U;
    constexpr int s = 3;
    uint64_t product = (uint64_t)u * magic;
    uint32_t hi = static_cast<uint32_t>(product >> 32);
    q = hi >> s;   // magic number does not match the formula
    r = u - q * 7U;
}
```

**Reproduction**
For `u=7`, expected `q=1, r=0`; actual `q=0, r=7`.
The Sigma result became `opt=1.0` versus `ref=0.020408` - completely blown up.

**Root cause**
The magic number and the computation formula are bound together as a pair. You cannot copy a magic number from the internet and drop it into the same template. b=7 is a special divisor and cannot use the simple b3/b5 template.

---

### Pitfall 2: The truncated div7 circulating online, missing the add + carry correction (shrxi)

In Hacker's Delight the div7 assembly is `shrxi` (shift right with carry in). C++ has no such instruction, so the carry must be simulated manually with 64-bit math. Most online examples simply omit this step.

```
// Broken version, missing carry handling
static inline void divmod7(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0x24924925U;
    uint64_t product = (uint64_t)u * magic;
    uint32_t q0 = static_cast<uint32_t>(product >> 32);
    q = q0 >> 3;  // missing q0+u and the carry capture
    r = u - q *7U;
}
```

**Symptom**
For u=7 it returns `q=0, r=7`, so the Sigma result is wrong.

Correct code after the fix:

```
// Correct: HD semantics, emulating shrxi (shift right with carry in)
static inline void divmod7(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0x24924925U;
    uint64_t product = (uint64_t)u * magic;
    uint32_t q0 = static_cast<uint32_t>(product >> 32);

    uint64_t temp = (uint64_t)q0 + u;
    uint32_t carry = static_cast<uint32_t>(temp >> 32);
    uint64_t combined = (static_cast<uint64_t>(carry) << 32) | (temp & 0xFFFFFFFFULL);
    q = static_cast<uint32_t>(combined >> 3);

    r = u - q * 7U;
}
```

> Key point: C++ has no hardware shift-with-carry, so the carry bit must be assembled manually.

---

### Pitfall 3: Cognitive trap - treating 12 unrolled rounds as lossless full precision

```
// Wrong: b3 expands only 12 rounds
float fast_sigma_b3(uint32_t i)
{
    uint32_t t = i;
    uint32_t q, r;
    double x = 0.0;
    divmod3(t, q, r); x += c0_3 * r; t = q;
    // ...only 12 rounds unrolled, higher base-b digits are simply dropped
    return static_cast<float>(x);
}
```

**Root cause**
For uint32, base3 has up to 21 digits and base5 up to 14 digits, so 12 rounds truncates the high-order terms.
**This is not mathematically lossless, it is an engineering approximation**, and the error must be validated.

> This project measures an error below 1e-5, acceptable for the target use cases. For strict equivalence with the original loop, expand 21 rounds for b3 and 14 rounds for b5.

---

### Pitfall 4: Stale build artifacts - edited the code but ran the old binary

Symptom: divmod7 was already fixed, yet the output was still the old wrong result.

> A very common Windows MSVC / CMake trap: old object files were never cleaned, so the program ran the old build product, not the source you just edited.
> Fix: clean the solution and do a full rebuild; on Linux/macOS delete the build directory entirely.

## 5. Final Measured Performance (Release, /O2)

Test scale: **10 million random uint32 values covering the full domain**
Test environment: MSVC with /O2 full optimization; precision guarantee: global error <= 1e-5, production-ready.

```
N = 10000000
b3: orig=31.19 ns/iter, opt=12.18 ns/iter
b5: orig=27.25 ns/iter, opt=13.81 ns/iter
b7: orig=28.94 ns/iter, opt=14.52 ns/iter
```

**Summary**

- b3: **2.56x** faster
- b5: **1.97x** faster
- b7: **1.99x** faster

Overall roughly a **2x speedup**, and the performance is extremely stable: no branch jitter, no iteration-time variance.

## 6. Engineering Trade-offs and Conclusions

### 6.1 Why a Uniform 12-Round Truncation?

1. **Controlled precision**: error within 1e-5, sufficient for graphics sampling, simulation and Halton sequences
2. **Balanced performance**: fully unrolling 21/14 rounds would add many instructions and erode the gains
3. **Uniform code**: the three functions are the same length, easier to maintain and to vectorize with SIMD later

### 6.2 Advantages of the Optimized Design

- No loops, no branches, the CPU pipeline stays full
- Magic-number multiplication replaces slow integer division
- Stable across the whole uint32 input range, no blow-up on large values
- About 2x speedup with engineering-acceptable precision

## 7. General Lessons

1. **Avoid runtime division whenever possible**: for fixed divisors, prefer magic-number multiplication.
2. **A magic number is not a universal lookup table**: magic numbers and formulas are bound together and cannot be mixed arbitrarily.
3. **Watch out for special divisors**: div7, for example, requires emulating the shift-with-carry `shrxi`, which online snippets often omit.
4. **Always test magic-number code over the whole domain**: it is very easy to have all small values correct while large values blow up.
5. **Engineering is not about mathematical perfection**: the precision/performance trade-off is the heart of the craft.

## 8. Where This Applies

- Bulk generation of Halton low-discrepancy sequences
- Ray tracing, path sampling, render denoising
- Quasi-Monte Carlo numerical integration
- Large-scale parallel numeric simulation

---

# Appendix: Complete Compilable Source

## CMakeLists.txt

```
cmake_minimum_required(VERSION 3.16)

project(HdMagicGen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable release optimizations (same settings used for the magic-number benchmark)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(hd_magic
    hd_magic.cpp
)
```

## hd_magic.cpp

```
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <random>
#include <chrono>

// Original reference implementation (baseline)
float sigma_v1(uint32_t b, uint32_t i) {
    const double inv_b = 1.0 / (double)b;
    double x = 0.0;
    double f = inv_b;
    while (i != 0) {
        const uint32_t i_div_b = i / b;
        const uint32_t i_mod_b = i - i_div_b * b;
        x += f * (double)i_mod_b;
        i = i_div_b;
        f *= inv_b;
    }
    return static_cast<float>(x);
}

// ========= divmod helpers =========
static inline void divmod3(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0xAAAAAAABU;
    constexpr int s = 1;
    uint64_t product = (uint64_t)u * magic;
    uint32_t hi = static_cast<uint32_t>(product >> 32);
    q = hi >> s;
    r = u - q * 3U;
}

static inline void divmod5(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0xCCCCCCCDU;
    constexpr int s = 2;
    uint64_t product = (uint64_t)u * magic;
    uint32_t hi = static_cast<uint32_t>(product >> 32);
    q = hi >> s;
    r = u - q * 5U;
}

// ===== divmod7: native division baseline (100% correct, kept to validate the fast_sigma_b7 logic) =====
/*static inline void divmod7(uint32_t u, uint32_t &q, uint32_t &r)
{
    q = u / 7U;
    r = u % 7U;
}*/

static inline void divmod7(uint32_t u, uint32_t &q, uint32_t &r)
{
    constexpr uint32_t magic = 0x24924925U;
    uint64_t product = (uint64_t)u * magic;
    uint32_t q0 = static_cast<uint32_t>(product >> 32);

    // add q0 + u and capture the carry
    uint64_t temp = (uint64_t)q0 + u;
    uint32_t carry = (temp >> 32) & 1U;

    // shrxi q, temp, 3: place the carry in the top bit, then shift right by 3
    uint64_t combined = ( (uint64_t)carry << 32 ) | (temp & 0xFFFFFFFFULL);
    q = static_cast<uint32_t>(combined >> 3);

    r = u - q * 7U;
}



// ========= fast_sigma_b3 (12 rounds, engineering approximation, error < 1e-5) =========
constexpr float inv3 = 1.0 / 3.0;
constexpr float c0_3 = inv3;
constexpr float c1_3 = c0_3 * inv3;
constexpr float c2_3 = c1_3 * inv3;
constexpr float c3_3 = c2_3 * inv3;
constexpr float c4_3 = c3_3 * inv3;
constexpr float c5_3 = c4_3 * inv3;
constexpr float c6_3 = c5_3 * inv3;
constexpr float c7_3 = c6_3 * inv3;
constexpr float c8_3 = c7_3 * inv3;
constexpr float c9_3 = c8_3 * inv3;
constexpr float c10_3 = c9_3 * inv3;
constexpr float c11_3 = c10_3 * inv3;

float fast_sigma_b3(uint32_t i)
{
    uint32_t t = i;
    uint32_t q, r;
    float x = 0.0;

    divmod3(t, q, r); x += c0_3 * r; t = q;
    divmod3(t, q, r); x += c1_3 * r; t = q;
    divmod3(t, q, r); x += c2_3 * r; t = q;
    divmod3(t, q, r); x += c3_3 * r; t = q;
    divmod3(t, q, r); x += c4_3 * r; t = q;
    divmod3(t, q, r); x += c5_3 * r; t = q;
    divmod3(t, q, r); x += c6_3 * r; t = q;
    divmod3(t, q, r); x += c7_3 * r; t = q;
    divmod3(t, q, r); x += c8_3 * r; t = q;
    divmod3(t, q, r); x += c9_3 * r; t = q;
    divmod3(t, q, r); x += c10_3 * r; t = q;
    divmod3(t, q, r); x += c11_3 * r; t = q;

    return static_cast<float>(x);
}

// ========= fast_sigma_b5 (12 rounds, engineering approximation, error < 1e-5) =========
constexpr float inv5 = 1.0 / 5.0;
constexpr float c0_5 = inv5;
constexpr float c1_5 = c0_5 * inv5;
constexpr float c2_5 = c1_5 * inv5;
constexpr float c3_5 = c2_5 * inv5;
constexpr float c4_5 = c3_5 * inv5;
constexpr float c5_5 = c4_5 * inv5;
constexpr float c6_5 = c5_5 * inv5;
constexpr float c7_5 = c6_5 * inv5;
constexpr float c8_5 = c7_5 * inv5;
constexpr float c9_5 = c8_5 * inv5;
constexpr float c10_5 = c9_5 * inv5;
constexpr float c11_5 = c10_5 * inv5;

float fast_sigma_b5(uint32_t i)
{
    uint32_t t = i;
    uint32_t q, r;
    float x = 0.0;

    divmod5(t, q, r); x += c0_5 * r; t = q;
    divmod5(t, q, r); x += c1_5 * r; t = q;
    divmod5(t, q, r); x += c2_5 * r; t = q;
    divmod5(t, q, r); x += c3_5 * r; t = q;
    divmod5(t, q, r); x += c4_5 * r; t = q;
    divmod5(t, q, r); x += c5_5 * r; t = q;
    divmod5(t, q, r); x += c6_5 * r; t = q;
    divmod5(t, q, r); x += c7_5 * r; t = q;
    divmod5(t, q, r); x += c8_5 * r; t = q;
    divmod5(t, q, r); x += c9_5 * r; t = q;
    divmod5(t, q, r); x += c10_5 * r; t = q;
    divmod5(t, q, r); x += c11_5 * r; t = q;

    return static_cast<float>(x);
}

// ========= fast_sigma_b7 (12 rounds: base 7 needs exactly 12 digits) =========
constexpr float inv7 = 1.0 / 7.0;
constexpr float c0_7 = inv7;
constexpr float c1_7 = c0_7 * inv7;
constexpr float c2_7 = c1_7 * inv7;
constexpr float c3_7 = c2_7 * inv7;
constexpr float c4_7 = c3_7 * inv7;
constexpr float c5_7 = c4_7 * inv7;
constexpr float c6_7 = c5_7 * inv7;
constexpr float c7_7 = c6_7 * inv7;
constexpr float c8_7 = c7_7 * inv7;
constexpr float c9_7 = c8_7 * inv7;
constexpr float c10_7 = c9_7 * inv7;
constexpr float c11_7 = c10_7 * inv7;

float fast_sigma_b7(uint32_t i)
{
    uint32_t t = i;
    uint32_t q, r;
    float x = 0.0;

    divmod7(t, q, r); x += c0_7 * r; t = q;
    divmod7(t, q, r); x += c1_7 * r; t = q;
    divmod7(t, q, r); x += c2_7 * r; t = q;
    divmod7(t, q, r); x += c3_7 * r; t = q;
    divmod7(t, q, r); x += c4_7 * r; t = q;
    divmod7(t, q, r); x += c5_7 * r; t = q;
    divmod7(t, q, r); x += c6_7 * r; t = q;
    divmod7(t, q, r); x += c7_7 * r; t = q;
    divmod7(t, q, r); x += c8_7 * r; t = q;
    divmod7(t, q, r); x += c9_7 * r; t = q;
    divmod7(t, q, r); x += c10_7 * r; t = q;
    divmod7(t, q, r); x += c11_7 * r; t = q;

    return static_cast<float>(x);
}

//===== benchmark entry =====
void benchmark()
{
    const size_t N = 10'000'000;
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<uint32_t> dist(0, UINT32_MAX);

    // Pre-generate the random array so RNG cost stays out of the timed loops
    uint32_t* data = new uint32_t[N];
    for(size_t i=0; i<N; i++)
        data[i] = dist(gen);

    volatile float sink = 0.0f; // keep the compiler from optimizing the work away

    // b3
    auto t0 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += sigma_v1(3, data[i]);
    auto t1 = std::chrono::high_resolution_clock::now();

    auto t2 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += fast_sigma_b3(data[i]);
    auto t3 = std::chrono::high_resolution_clock::now();

    // b5
    auto t4 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += sigma_v1(5, data[i]);
    auto t5 = std::chrono::high_resolution_clock::now();

    auto t6 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += fast_sigma_b5(data[i]);
    auto t7 = std::chrono::high_resolution_clock::now();

    // b7
    auto t8 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += sigma_v1(7, data[i]);
    auto t9 = std::chrono::high_resolution_clock::now();

    auto t10 = std::chrono::high_resolution_clock::now();
    for(size_t i=0; i<N; i++) sink += fast_sigma_b7(data[i]);
    auto t11 = std::chrono::high_resolution_clock::now();

    auto ns = [](const auto& a, const auto& b) -> double {
        return std::chrono::duration<double, std::nano>(b-a).count();
    };

    printf("N = %zu\n", N);
    printf("b3: orig=%.2f ns/iter, opt=%.2f ns/iter\n", ns(t0,t1)/N, ns(t2,t3)/N);
    printf("b5: orig=%.2f ns/iter, opt=%.2f ns/iter\n", ns(t4,t5)/N, ns(t6,t7)/N);
    printf("b7: orig=%.2f ns/iter, opt=%.2f ns/iter\n", ns(t8,t9)/N, ns(t10,t11)/N);
    printf("sink = %f\n", sink);

    delete[] data;
}

int main()
{
    benchmark();

    const float random_eps = 1.0e-5f;

    // Exhaustive correctness check over the whole uint32 domain
    for(uint64_t i = 0; i <= UINT32_MAX; ++i)
    {
        uint32_t u = (uint32_t)i;

        float r3_ref = sigma_v1(3,u);
        float r3_opt = fast_sigma_b3(u);
        float r5_ref = sigma_v1(5,u);
        float r5_opt = fast_sigma_b5(u);
        float r7_ref = sigma_v1(7,u);
        float r7_opt = fast_sigma_b7(u);

        if (fabsf(r3_ref - r3_opt) > random_eps || !(r3_opt >= 0.0f && r3_opt <= 1.0f))
        {
            printf("u=%u, r3_ref=%f, r3_opt=%f\n", u, r3_ref, r3_opt);
            return 1;
        }

        if (fabsf(r5_ref - r5_opt) > random_eps || !(r5_opt >= 0.0f && r5_opt <= 1.0f))
        {
            printf("u=%u, r5_ref=%f, r5_opt=%f\n", u, r5_ref, r5_opt);
            return 1;
        }

        if (fabsf(r7_ref - r7_opt) > random_eps || !(r7_opt >= 0.0f && r7_opt <= 1.0f))
        {
            printf("u=%u, r7_ref=%f, r7_opt=%f\n", u, r7_ref, r7_opt);
            return 1;
        }

        if ((u & 0xFFFFFF) == 0)
        {
            printf(".");
        }
    }

    printf("finished\n");

    return 0;
}
```

> Build note: Release mode is mandatory - Debug-mode timings are meaningless. On Windows MSVC, always clean old build artifacts first, otherwise a stale object file will silently run instead of your freshly edited source.

## Build and Run

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/hd_magic          # Windows: build\Release\hd_magic.exe
```

The first phase benchmarks 10M random values and prints the timings. The second phase then verifies every uint32 value against the reference implementation and prints a dot every 16M values, so a full run takes a few minutes.

## License

MIT. See LICENSE.
