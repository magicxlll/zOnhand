/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pure-C SHA-256, SHA-512 & RFC 8032 Ed25519 signature verifier for `.zpk` packs.
 * Zero heap allocation, zero external TLS library header skew between ESP-IDF & sim.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} zpack_sha256_ctx_t;

void zpack_sha256_init(zpack_sha256_ctx_t *ctx);
void zpack_sha256_update(zpack_sha256_ctx_t *ctx, const void *data, size_t len);
void zpack_sha256_final(zpack_sha256_ctx_t *ctx, uint8_t out[32]);
void zpack_sha256_buf(const void *data, size_t len, uint8_t out[32]);

typedef struct {
    uint64_t state[8];
    uint64_t bitlen_lo;
    uint64_t bitlen_hi;
    uint8_t data[128];
    size_t datalen;
} zpack_sha512_ctx_t;

void zpack_sha512_init(zpack_sha512_ctx_t *ctx);
void zpack_sha512_update(zpack_sha512_ctx_t *ctx, const void *data, size_t len);
void zpack_sha512_final(zpack_sha512_ctx_t *ctx, uint8_t out[64]);

/** Verify RFC 8032 Ed25519 signature over msg[0..msg_len). Zero heap allocations. */
bool zpack_ed25519_verify(const uint8_t sig[64], const uint8_t *msg, size_t msg_len,
                          const uint8_t pubkey[32]);

/** Returns pointer to the embedded 32-byte official Ed25519 public key (NEVER private key). */
const uint8_t *zpack_crypto_trusted_pubkey(void);

#ifdef ZONHAND_HOST_TEST
void zpack_crypto_set_pubkey_for_test(const uint8_t pubkey[32]);
void zpack_crypto_reset_pubkey_for_test(void);
#endif

#ifdef __cplusplus
}
#endif
