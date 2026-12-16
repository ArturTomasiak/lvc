#include <bit>
#include <helper.hpp>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER)
#include <cpuid.h>
#include <immintrin.h>
#define LVC_SHA_NI
#endif

static constexpr uint32_t k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static void process_chunk(const uint8_t* chunk, uint32_t state[8]) {
    uint32_t w[16];
    for (uint8_t i = 0; i < 16; i++) {
        uint32_t word;
        std::memcpy(&word, chunk + i * 4, sizeof(word));

        if constexpr (std::endian::native == std::endian::little)
            word = __builtin_bswap32(word);

        w[i] = word;
    }

    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];
    uint32_t f = state[5];
    uint32_t g = state[6];
    uint32_t h = state[7];

#ifdef LVC_LINUX
#pragma GCC unroll 64
#endif
    for (uint8_t i = 0; i < 64; i++) {
        const uint32_t slot = i & 15;
        if (i >= 16) {
            const uint32_t x  = w[(i - 15) & 15];
            const uint32_t y  = w[(i - 2) & 15];
            const uint32_t s0 = std::rotr(x, 7) ^ std::rotr(x, 18) ^ (x >> 3);
            const uint32_t s1 = std::rotr(y, 17) ^ std::rotr(y, 19) ^ (y >> 10);
            w[slot] += s0 + w[(i - 7) & 15] + s1;
        }
        const uint32_t S1    = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const uint32_t ch    = g ^ (e & (f ^ g));
        const uint32_t temp1 = h + S1 + ch + k[i] + w[slot];
        const uint32_t S0    = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const uint32_t maj   = (a & b) ^ (c & (a ^ b));
        const uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

#ifdef LVC_SHA_NI

static bool has_sha256_extensions() {
    unsigned a, b, c, d;
    return __get_cpuid(1, &a, &b, &c, &d) && (c & bit_SSSE3) && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & bit_SHA);
}

__attribute__((target("sha,ssse3"))) static void sha256_blocks(const uint8_t* data, size_t count, uint32_t state[8]) {
    __m128i       abef = _mm_set_epi32(state[0], state[1], state[4], state[5]);
    __m128i       cdgh = _mm_set_epi32(state[2], state[3], state[6], state[7]);
    const __m128i swap = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);

    for (size_t block = 0; block < count; ++block, data += 64) {
        const __m128i prev_abef = abef;
        const __m128i prev_cdgh = cdgh;
        __m128i       w[4];

#pragma GCC unroll 16
        for (int i = 0; i < 16; ++i) {
            const int j = i & 3;

            if (i < 4) {
                w[j] = _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data + 16 * i)), swap);
            } else {
                __m128i next = _mm_sha256msg1_epu32(w[j], w[(j + 1) & 3]);
                next         = _mm_add_epi32(next, _mm_alignr_epi8(w[(j + 3) & 3], w[(j + 2) & 3], 4));
                w[j]         = _mm_sha256msg2_epu32(next, w[(j + 3) & 3]);
            }

            const __m128i wk = _mm_add_epi32(w[j], _mm_loadu_si128(reinterpret_cast<const __m128i*>(k + 4 * i)));
            cdgh             = _mm_sha256rnds2_epu32(cdgh, abef, wk);
            abef             = _mm_sha256rnds2_epu32(abef, cdgh, _mm_shuffle_epi32(wk, 0x0e));
        }

        abef = _mm_add_epi32(abef, prev_abef);
        cdgh = _mm_add_epi32(cdgh, prev_cdgh);
    }

    const __m128i feba = _mm_shuffle_epi32(abef, 0x1b);
    const __m128i hgdc = _mm_shuffle_epi32(cdgh, 0x1b);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(state), _mm_unpacklo_epi64(feba, hgdc));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(state + 4), _mm_unpackhi_epi64(feba, hgdc));
}

#endif

void sha256(const char* in, uint64_t in_len, char out[65]) {
    if (!out || (!in && in_len))
        return;
    uint64_t bit_len   = in_len << 3;
    size_t   remainder = in_len % 64;
    uint8_t  padding[128];
    if (remainder)
        memcpy(padding, in + in_len - remainder, remainder);
    padding[remainder] = 0x80;

    size_t       in_chunks      = in_len >> 6;
    size_t       padding_chunks = remainder >= 56 ? 2 : 1;
    const size_t padding_size   = padding_chunks * 64;

    memset(padding + remainder + 1, 0, padding_size - remainder - 1);

    for (int i = 0; i < 8; ++i)
        padding[((64 * padding_chunks) - 8) + i] = bit_len >> (56 - i * 8);

    uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

#ifdef LVC_SHA_NI
    static const bool accelerated = has_sha256_extensions();
    if (accelerated) {
        if (in_chunks)
            sha256_blocks(reinterpret_cast<const uint8_t*>(in), in_chunks, state);

        sha256_blocks(padding, padding_chunks, state);
    } else
#endif
    {
        for (size_t i = 0; i < in_chunks; i++)
            process_chunk(reinterpret_cast<const uint8_t*>(in) + i * 64, state);

        for (size_t i = 0; i < padding_chunks; i++)
            process_chunk(padding + i * 64, state);
    }

    static constexpr char hex[] = "0123456789abcdef";

    size_t output_index = 0;

    for (uint32_t word : state)
        for (int shift = 28; shift >= 0; shift -= 4)
            out[output_index++] = hex[(word >> shift) & 0x0f];

    out[64] = '\0';
}