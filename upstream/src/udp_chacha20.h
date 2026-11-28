#ifndef SS_UDP_CHACHA20_H
#define SS_UDP_CHACHA20_H

#include <stddef.h>
#include <stdint.h>

int udp_chacha20_xor(uint8_t *out, const uint8_t *in, size_t len,
                     const uint8_t *nonce, const uint8_t *key);
void udp_chacha20_cleanup(void);

#endif
