/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Standalone pure-C SHA-256, SHA-512, and RFC 8032 Ed25519 verifier (TweetNaCl-style GF(2^255-19)).
 */

#include "zpack_crypto.h"

#include <string.h>

/* Official zOnhand pack Ed25519 public key (`zonhand-pack-2026-v1`). NEVER store private key here! */
static const uint8_t s_official_pubkey[32] = {
    0x66u, 0x22u, 0x2Bu, 0xF6u, 0xBFu, 0x34u, 0x0Bu, 0x05u,
    0xF9u, 0x66u, 0x46u, 0x1Bu, 0x48u, 0x6Fu, 0x72u, 0xF7u,
    0xF3u, 0x38u, 0x03u, 0x0Fu, 0x1Eu, 0xDEu, 0xB6u, 0xCEu,
    0x3Fu, 0x10u, 0xB5u, 0xA3u, 0xEAu, 0xF9u, 0x88u, 0x91u,
};

#ifdef ZONHAND_HOST_TEST
static uint8_t s_test_pubkey[32];
static bool s_use_test_pubkey = false;

void zpack_crypto_set_pubkey_for_test(const uint8_t pubkey[32]) {
    if (pubkey) {
        memcpy(s_test_pubkey, pubkey, 32u);
        s_use_test_pubkey = true;
    }
}

void zpack_crypto_reset_pubkey_for_test(void) {
    s_use_test_pubkey = false;
    memset(s_test_pubkey, 0, sizeof(s_test_pubkey));
}
#endif

const uint8_t *zpack_crypto_trusted_pubkey(void) {
#ifdef ZONHAND_HOST_TEST
    if (s_use_test_pubkey) return s_test_pubkey;
#endif
    return s_official_pubkey;
}

/* =========================================================================
 * SHA-256
 * ========================================================================= */

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static const uint32_t K256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static void sha256_transform(zpack_sha256_ctx_t *ctx, const uint8_t block[64]) {
    uint32_t m[64];
    for (unsigned i = 0u, j = 0u; i < 16u; ++i, j += 4u) {
        m[i] = ((uint32_t)block[j] << 24) | ((uint32_t)block[j + 1u] << 16) |
               ((uint32_t)block[j + 2u] << 8) | (uint32_t)block[j + 3u];
    }
    for (unsigned i = 16u; i < 64u; ++i) {
        uint32_t s0 = rotr32(m[i - 15u], 7u) ^ rotr32(m[i - 15u], 18u) ^ (m[i - 15u] >> 3);
        uint32_t s1 = rotr32(m[i - 2u], 17u) ^ rotr32(m[i - 2u], 19u) ^ (m[i - 2u] >> 10);
        m[i] = m[i - 16u] + s0 + m[i - 7u] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (unsigned i = 0u; i < 64u; ++i) {
        uint32_t S1 = rotr32(e, 6u) ^ rotr32(e, 11u) ^ rotr32(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + m[i];
        uint32_t S0 = rotr32(a, 2u) ^ rotr32(a, 13u) ^ rotr32(a, 22u);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void zpack_sha256_init(zpack_sha256_ctx_t *ctx) {
    if (!ctx) return;
    ctx->datalen = 0u;
    ctx->bitlen = 0u;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

void zpack_sha256_update(zpack_sha256_ctx_t *ctx, const void *data, size_t len) {
    if (!ctx || (!data && len)) return;
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0u; i < len; ++i) {
        ctx->data[ctx->datalen++] = p[i];
        if (ctx->datalen == 64u) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512u;
            ctx->datalen = 0u;
        }
    }
}

void zpack_sha256_final(zpack_sha256_ctx_t *ctx, uint8_t out[32]) {
    if (!ctx || !out) return;
    size_t i = ctx->datalen;
    if (ctx->datalen < 56u) {
        ctx->data[i++] = 0x80u;
        while (i < 56u) ctx->data[i++] = 0x00u;
    } else {
        ctx->data[i++] = 0x80u;
        while (i < 64u) ctx->data[i++] = 0x00u;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56u);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    for (unsigned k = 0u; k < 8u; ++k) {
        ctx->data[56u + k] = (uint8_t)((ctx->bitlen >> ((7u - k) * 8u)) & 0xFFu);
    }
    sha256_transform(ctx, ctx->data);
    for (unsigned k = 0u; k < 8u; ++k) {
        out[k * 4u + 0u] = (uint8_t)((ctx->state[k] >> 24) & 0xFFu);
        out[k * 4u + 1u] = (uint8_t)((ctx->state[k] >> 16) & 0xFFu);
        out[k * 4u + 2u] = (uint8_t)((ctx->state[k] >> 8) & 0xFFu);
        out[k * 4u + 3u] = (uint8_t)(ctx->state[k] & 0xFFu);
    }
}

void zpack_sha256_buf(const void *data, size_t len, uint8_t out[32]) {
    zpack_sha256_ctx_t ctx;
    zpack_sha256_init(&ctx);
    zpack_sha256_update(&ctx, data, len);
    zpack_sha256_final(&ctx, out);
}

/* =========================================================================
 * SHA-512
 * ========================================================================= */

static inline uint64_t rotr64(uint64_t x, unsigned n) {
    return (x >> n) | (x << (64u - n));
}

static const uint64_t K512[80] = {
    UINT64_C(0x428a2f98d728ae22), UINT64_C(0x7137449123ef65cd), UINT64_C(0xb5c0fbcfec4d3b2f), UINT64_C(0xe9b5dba58189dbbc),
    UINT64_C(0x3956c25bf348b538), UINT64_C(0x59f111f1b605d019), UINT64_C(0x923f82a4af194f9b), UINT64_C(0xab1c5ed5da6d8118),
    UINT64_C(0xd807aa98a3030242), UINT64_C(0x12835b0145706fbe), UINT64_C(0x243185be4ee4b28c), UINT64_C(0x550c7dc3d5ffb4e2),
    UINT64_C(0x72be5d74f27b896f), UINT64_C(0x80deb1fe3b1696b1), UINT64_C(0x9bdc06a725c71235), UINT64_C(0xc19bf174cf692694),
    UINT64_C(0xe49b69c19ef14ad2), UINT64_C(0xefbe4786384f25e3), UINT64_C(0x0fc19dc68b8cd5b5), UINT64_C(0x240ca1cc77ac9c65),
    UINT64_C(0x2de92c6f592b0275), UINT64_C(0x4a7484aa6ea6e483), UINT64_C(0x5cb0a9dcbd41fbd4), UINT64_C(0x76f988da831153b5),
    UINT64_C(0x983e5152ee66dfab), UINT64_C(0xa831c66d2db43210), UINT64_C(0xb00327c898fb213f), UINT64_C(0xbf597fc7beef0ee4),
    UINT64_C(0xc6e00bf33da88fc2), UINT64_C(0xd5a79147930aa725), UINT64_C(0x06ca6351e003826f), UINT64_C(0x142929670a0e6e70),
    UINT64_C(0x27b70a8546d22ffc), UINT64_C(0x2e1b21385c26c926), UINT64_C(0x4d2c6dfc5ac42aed), UINT64_C(0x53380d139d95b3df),
    UINT64_C(0x650a73548baf63de), UINT64_C(0x766a0abb3c77b2a8), UINT64_C(0x81c2c92e47edaee6), UINT64_C(0x92722c851482353b),
    UINT64_C(0xa2bfe8a14cf10364), UINT64_C(0xa81a664bbc423001), UINT64_C(0xc24b8b70d0f89791), UINT64_C(0xc76c51a30654be30),
    UINT64_C(0xd192e819d6ef5218), UINT64_C(0xd69906245565a910), UINT64_C(0xf40e35855771202a), UINT64_C(0x106aa07032bbd1b8),
    UINT64_C(0x19a4c116b8d2d0c8), UINT64_C(0x1e376c085141ab53), UINT64_C(0x2748774cdf8eeb99), UINT64_C(0x34b0bcb5e19b48a8),
    UINT64_C(0x391c0cb3c5c95a63), UINT64_C(0x4ed8aa4ae3418acb), UINT64_C(0x5b9cca4f7763e373), UINT64_C(0x682e6ff3d6b2b8a3),
    UINT64_C(0x748f82ee5defb2fc), UINT64_C(0x78a5636f43172f60), UINT64_C(0x84c87814a1f0ab72), UINT64_C(0x8cc702081a6439ec),
    UINT64_C(0x90befffa23631e28), UINT64_C(0xa4506cebde82bde9), UINT64_C(0xbef9a3f7b2c67915), UINT64_C(0xc67178f2e372532b),
    UINT64_C(0xca273eceea26619c), UINT64_C(0xd186b8c721c0c207), UINT64_C(0xeada7dd6cde0eb1e), UINT64_C(0xf57d4f7fee6ed178),
    UINT64_C(0x06f067aa72176fba), UINT64_C(0x0a637dc5a2c898a6), UINT64_C(0x113f9804bef90dae), UINT64_C(0x1b710b35131c471b),
    UINT64_C(0x28db77f523047d84), UINT64_C(0x32caab7b40c72493), UINT64_C(0x3c9ebe0a15c9bebc), UINT64_C(0x431d67c49c100d4c),
    UINT64_C(0x4cc5d4becb3e42b6), UINT64_C(0x597f299cfc657e2a), UINT64_C(0x5fcb6fab3ad6faec), UINT64_C(0x6c44198c4a475817),
};

static void sha512_transform(zpack_sha512_ctx_t *ctx, const uint8_t block[128]) {
    uint64_t w[80];
    for (unsigned i = 0u, j = 0u; i < 16u; ++i, j += 8u) {
        w[i] = ((uint64_t)block[j] << 56) | ((uint64_t)block[j + 1u] << 48) |
               ((uint64_t)block[j + 2u] << 40) | ((uint64_t)block[j + 3u] << 32) |
               ((uint64_t)block[j + 4u] << 24) | ((uint64_t)block[j + 5u] << 16) |
               ((uint64_t)block[j + 6u] << 8) | (uint64_t)block[j + 7u];
    }
    for (unsigned i = 16u; i < 80u; ++i) {
        uint64_t s0 = rotr64(w[i - 15u], 1u) ^ rotr64(w[i - 15u], 8u) ^ (w[i - 15u] >> 7);
        uint64_t s1 = rotr64(w[i - 2u], 19u) ^ rotr64(w[i - 2u], 61u) ^ (w[i - 2u] >> 6);
        w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }

    uint64_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint64_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (unsigned i = 0u; i < 80u; ++i) {
        uint64_t S1 = rotr64(e, 14u) ^ rotr64(e, 18u) ^ rotr64(e, 41u);
        uint64_t ch = (e & f) ^ ((~e) & g);
        uint64_t t1 = h + S1 + ch + K512[i] + w[i];
        uint64_t S0 = rotr64(a, 28u) ^ rotr64(a, 34u) ^ rotr64(a, 39u);
        uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint64_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void zpack_sha512_init(zpack_sha512_ctx_t *ctx) {
    if (!ctx) return;
    ctx->datalen = 0u;
    ctx->bitlen_lo = 0u;
    ctx->bitlen_hi = 0u;
    ctx->state[0] = UINT64_C(0x6a09e667f3bcc908); ctx->state[1] = UINT64_C(0xbb67ae8584caa73b);
    ctx->state[2] = UINT64_C(0x3c6ef372fe94f82b); ctx->state[3] = UINT64_C(0xa54ff53a5f1d36f1);
    ctx->state[4] = UINT64_C(0x510e527fade682d1); ctx->state[5] = UINT64_C(0x9b05688c2b3e6c1f);
    ctx->state[6] = UINT64_C(0x1f83d9abfb41bd6b); ctx->state[7] = UINT64_C(0x5be0cd19137e2179);
}

static void sha512_add_bits(zpack_sha512_ctx_t *ctx, uint64_t bits) {
    uint64_t prev = ctx->bitlen_lo;
    ctx->bitlen_lo += bits;
    if (ctx->bitlen_lo < prev) ctx->bitlen_hi += 1u;
}

void zpack_sha512_update(zpack_sha512_ctx_t *ctx, const void *data, size_t len) {
    if (!ctx || (!data && len)) return;
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0u; i < len; ++i) {
        ctx->data[ctx->datalen++] = p[i];
        if (ctx->datalen == 128u) {
            sha512_transform(ctx, ctx->data);
            sha512_add_bits(ctx, 1024u);
            ctx->datalen = 0u;
        }
    }
}

void zpack_sha512_final(zpack_sha512_ctx_t *ctx, uint8_t out[64]) {
    if (!ctx || !out) return;
    size_t i = ctx->datalen;
    sha512_add_bits(ctx, (uint64_t)ctx->datalen * 8u);
    if (ctx->datalen < 112u) {
        ctx->data[i++] = 0x80u;
        while (i < 112u) ctx->data[i++] = 0x00u;
    } else {
        ctx->data[i++] = 0x80u;
        while (i < 128u) ctx->data[i++] = 0x00u;
        sha512_transform(ctx, ctx->data);
        memset(ctx->data, 0, 112u);
    }
    for (unsigned k = 0u; k < 8u; ++k) {
        ctx->data[112u + k] = (uint8_t)((ctx->bitlen_hi >> ((7u - k) * 8u)) & 0xFFu);
        ctx->data[120u + k] = (uint8_t)((ctx->bitlen_lo >> ((7u - k) * 8u)) & 0xFFu);
    }
    sha512_transform(ctx, ctx->data);
    for (unsigned k = 0u; k < 8u; ++k) {
        for (unsigned b = 0u; b < 8u; ++b) {
            out[k * 8u + b] = (uint8_t)((ctx->state[k] >> ((7u - b) * 8u)) & 0xFFu);
        }
    }
}

/* =========================================================================
 * Ed25519 Verification (TweetNaCl 16-limb radix 2^16 arithmetic mod 2^255-19)
 * ========================================================================= */

typedef int64_t gf_t[16];

static const gf_t GF_D = {
    0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
    0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203
};
static const gf_t GF_D2 = {
    0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
    0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406
};
static const gf_t GF_X = {
    0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
    0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169
};
static const gf_t GF_Y = {
    0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
    0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666
};
static const gf_t GF_I = {
    0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
    0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83
};

static void gf_set(gf_t o, const gf_t a) {
    for (int i = 0; i < 16; ++i) o[i] = a[i];
}

static void gf_car(gf_t o) {
    for (int i = 0; i < 16; ++i) {
        o[i] += (1 << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

static void gf_sel(gf_t p, gf_t q, int b) {
    int64_t c = ~(int64_t)(b - 1);
    for (int i = 0; i < 16; ++i) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void gf_add(gf_t o, const gf_t a, const gf_t b) {
    for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
}

static void gf_sub(gf_t o, const gf_t a, const gf_t b) {
    for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
}

static void gf_mul(gf_t o, const gf_t a, const gf_t b) {
    int64_t t[31];
    for (int i = 0; i < 31; ++i) t[i] = 0;
    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
    }
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    gf_car(o);
    gf_car(o);
}

static void gf_sqr(gf_t o, const gf_t a) { gf_mul(o, a, a); }

static void gf_inv(gf_t o, const gf_t i) {
    gf_t c;
    gf_set(c, i);
    for (int a = 253; a >= 0; --a) {
        gf_sqr(c, c);
        if (a != 2 && a != 4) gf_mul(c, c, i);
    }
    gf_set(o, c);
}

static void gf_pow2523(gf_t o, const gf_t i) {
    gf_t c;
    gf_set(c, i);
    for (int a = 250; a >= 0; --a) {
        gf_sqr(c, c);
        if (a != 1) gf_mul(c, c, i);
    }
    gf_set(o, c);
}

static void gf_pack(uint8_t o[32], const gf_t n) {
    gf_t m, t;
    gf_set(t, n);
    gf_car(t);
    gf_car(t);
    gf_car(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = (int)((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        gf_sel(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i] = (uint8_t)(t[i] & 0xff);
        o[2 * i + 1] = (uint8_t)(t[i] >> 8);
    }
}

static void gf_unpack(gf_t o, const uint8_t n[32]) {
    for (int i = 0; i < 16; ++i) {
        o[i] = (int64_t)n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    }
    o[15] &= 0x7fff;
}

static int gf_neq(const gf_t a, const gf_t b) {
    uint8_t c[32], d[32];
    gf_pack(c, a);
    gf_pack(d, b);
    uint8_t x = 0;
    for (int i = 0; i < 32; ++i) x |= c[i] ^ d[i];
    return x != 0;
}

static int gf_par(const gf_t a) {
    uint8_t d[32];
    gf_pack(d, a);
    return d[0] & 1;
}

static void pt_add(gf_t p[4], gf_t q[4]) {
    gf_t a, b, c, d, t, e, f, g, h;
    gf_sub(a, p[1], p[0]);
    gf_sub(t, q[1], q[0]);
    gf_mul(a, a, t);
    gf_add(b, p[0], p[1]);
    gf_add(t, q[0], q[1]);
    gf_mul(b, b, t);
    gf_mul(c, p[3], q[3]);
    gf_mul(c, c, GF_D2);
    gf_mul(d, p[2], q[2]);
    gf_add(d, d, d);
    gf_sub(e, b, a);
    gf_sub(f, d, c);
    gf_add(g, d, c);
    gf_add(h, b, a);
    gf_mul(p[0], e, f);
    gf_mul(p[1], h, g);
    gf_mul(p[2], g, f);
    gf_mul(p[3], e, h);
}

static void pt_cswap(gf_t p[4], gf_t q[4], uint8_t b) {
    for (int i = 0; i < 4; ++i) gf_sel(p[i], q[i], b);
}

static void pt_pack(uint8_t r[32], gf_t p[4]) {
    gf_t tx, ty, zi;
    gf_inv(zi, p[2]);
    gf_mul(tx, p[0], zi);
    gf_mul(ty, p[1], zi);
    gf_pack(r, ty);
    r[31] ^= (uint8_t)(gf_par(tx) << 7);
}

static int pt_unpack_neg(gf_t r[4], const uint8_t p[32]) {
    gf_t t, chk, num, den, den2, den4, den6;
    gf_t gf0 = {0}, gf1 = {1};
    gf_set(r[2], gf1);
    gf_unpack(r[1], p);
    gf_sqr(num, r[1]);
    gf_mul(den, num, GF_D);
    gf_sub(num, num, r[2]);
    gf_add(den, r[2], den);
    gf_sqr(den2, den);
    gf_sqr(den4, den2);
    gf_mul(den6, den4, den2);
    gf_mul(t, den6, num);
    gf_mul(t, t, den);
    gf_pow2523(t, t);
    gf_mul(t, t, num);
    gf_mul(t, t, den);
    gf_mul(t, t, den);
    gf_mul(r[0], t, den);
    gf_sqr(chk, r[0]);
    gf_mul(chk, chk, den);
    if (gf_neq(chk, num)) gf_mul(r[0], r[0], GF_I);
    gf_sqr(chk, r[0]);
    gf_mul(chk, chk, den);
    if (gf_neq(chk, num)) return -1;
    if (gf_par(r[0]) == (p[31] >> 7)) gf_sub(r[0], gf0, r[0]);
    gf_mul(r[3], r[0], r[1]);
    return 0;
}

static void pt_scalarmult(gf_t p[4], gf_t q[4], const uint8_t s[32]) {
    gf_t gf0 = {0}, gf1 = {1};
    gf_set(p[0], gf0);
    gf_set(p[1], gf1);
    gf_set(p[2], gf1);
    gf_set(p[3], gf0);
    for (int i = 255; i >= 0; --i) {
        uint8_t b = (uint8_t)((s[i / 8] >> (i & 7)) & 1u);
        pt_cswap(p, q, b);
        pt_add(q, p);
        pt_add(p, p);
        pt_cswap(p, q, b);
    }
}

static void pt_scalarbase(gf_t p[4], const uint8_t s[32]) {
    gf_t q[4];
    gf_set(q[0], GF_X);
    gf_set(q[1], GF_Y);
    gf_t gf1 = {1};
    gf_set(q[2], gf1);
    gf_mul(q[3], GF_X, GF_Y);
    pt_scalarmult(p, q, s);
}

static const uint8_t L_ORDER[32] = {
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58,
    0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10
};

static bool scalar_lt_l(const uint8_t s[32]) {
    for (int i = 31; i >= 0; --i) {
        if (s[i] < L_ORDER[i]) return true;
        if (s[i] > L_ORDER[i]) return false;
    }
    return false;
}

static void modL(uint8_t *r, int64_t x[64]) {
    int64_t carry;
    for (int i = 63; i >= 32; --i) {
        carry = 0;
        for (int j = i - 32, k = i - 12; j < k; ++j) {
            x[j] += carry - 16 * x[i] * (int64_t)L_ORDER[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    carry = 0;
    for (int j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * (int64_t)L_ORDER[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; ++j) {
        x[j] -= carry * (int64_t)L_ORDER[j];
    }
    for (int i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = (uint8_t)(x[i] & 255);
    }
}

static void reduce_scalar64(uint8_t r[64]) {
    int64_t x[64];
    for (int i = 0; i < 64; ++i) x[i] = (int64_t)r[i];
    modL(r, x);
    memset(r + 32, 0, 32);
}

bool zpack_ed25519_verify(const uint8_t sig[64], const uint8_t *msg, size_t msg_len,
                          const uint8_t pubkey[32]) {
    if (!sig || !pubkey || (!msg && msg_len)) return false;
    if (!scalar_lt_l(sig + 32)) return false;

    gf_t p[4], q[4];
    if (pt_unpack_neg(q, pubkey) != 0) return false;

    /* h = SHA-512(R || A || msg) mod L */
    uint8_t h[64];
    zpack_sha512_ctx_t ctx;
    zpack_sha512_init(&ctx);
    zpack_sha512_update(&ctx, sig, 32u);
    zpack_sha512_update(&ctx, pubkey, 32u);
    zpack_sha512_update(&ctx, msg, msg_len);
    zpack_sha512_final(&ctx, h);
    reduce_scalar64(h);

    /* p = [h](-A), q = [S]B => R' = p + q = [S]B - [h]A; check R' == R */
    pt_scalarmult(p, q, h);
    pt_scalarbase(q, sig + 32);
    pt_add(p, q);

    uint8_t t[32];
    pt_pack(t, p);
    uint8_t diff = 0u;
    for (int i = 0; i < 32; ++i) diff |= (uint8_t)(t[i] ^ sig[i]);
    return diff == 0u;
}
