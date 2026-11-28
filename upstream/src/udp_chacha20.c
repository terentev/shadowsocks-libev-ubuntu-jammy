/* SPDX-License-Identifier: GPL-3.0-or-later */

#include <limits.h>
#include <openssl/evp.h>
#include <sodium.h>
#include <string.h>

#include "udp_chacha20.h"

/* UDP runs on the tunnel's single event loop. */
static EVP_CIPHER_CTX *packet_ctx;

void
udp_chacha20_cleanup(void)
{
    EVP_CIPHER_CTX_free(packet_ctx);
    packet_ctx = NULL;
}

int
udp_chacha20_xor(uint8_t *out, const uint8_t *in, size_t len,
                 const uint8_t *nonce, const uint8_t *key)
{
    if (len > INT_MAX)
        return -1;

    /* UDP starts at block zero. Even the largest datagram cannot wrap the
     * low 32 bits of OpenSSL's ChaCha20 counter. */
    uint8_t iv[sizeof(uint32_t) + crypto_stream_chacha20_ietf_NONCEBYTES] = { 0 };
    memcpy(iv + sizeof(uint32_t), nonce, crypto_stream_chacha20_ietf_NONCEBYTES);

    const EVP_CIPHER *type = NULL;
    if (packet_ctx == NULL) {
        packet_ctx = EVP_CIPHER_CTX_new();
        type = EVP_chacha20();
    }
    int written;
    if (packet_ctx != NULL &&
        EVP_EncryptInit_ex(packet_ctx, type, NULL, key, iv) == 1 &&
        EVP_EncryptUpdate(packet_ctx, out, &written, in, (int)len) == 1 &&
        written == (int)len) {
        return 0;
    }
    udp_chacha20_cleanup();
    return -1;
}
