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