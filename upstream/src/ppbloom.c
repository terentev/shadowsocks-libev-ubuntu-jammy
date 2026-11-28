/*
 * ppbloom.c - Ping-Pong Bloom Filter for nonce reuse detection
 *
 * Copyright (C) 2013 - 2019, Max Lv <max.c.lv@gmail.com>
 *
 * This file is part of the shadowsocks-libev.
 *
 * shadowsocks-libev is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * shadowsocks-libev is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with shadowsocks-libev; see the file COPYING. If not, see
 * <http://www.gnu.org/licenses/>.
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "bloom.h"
#include "ppbloom.h"
#include "utils.h"

#define PING 0
#define PONG 1

#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
/* Same MurmurHash2 implementation as the system libbloom. */
extern uint32_t murmurhash2(const void *buffer, int len, uint32_t seed);

static unsigned char *ppbloom[2];
static uint32_t bits, hashes;
static size_t bytes;
#ifdef SS_TUNNEL_BLOOM_FAST_INDEX
static uint64_t bit_index_multiplier;
#endif
#else
static struct bloom ppbloom[2];
#endif
static int bloom_count[2];
static int current;
static int entries;

int
ppbloom_init(int n, double e)
{
    int err;
    entries = n / 2;
#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
    /* Obtain the public geometry from libbloom and own the bit arrays. */
    struct bloom shape;
    err = bloom_init(&shape, entries, e);
    if (err)
        return err;
    bits = shape.bits;
    bytes = shape.bytes;
    hashes = shape.hashes;
#ifdef SS_TUNNEL_BLOOM_FAST_INDEX
    bit_index_multiplier = UINT64_MAX / bits + UINT64_C(1);
#endif
    bloom_free(&shape);
    for (int i = PING; i <= PONG; i++) {
        ppbloom[i] = ss_malloc(bytes);
        memset(ppbloom[i], 0, bytes);
    }
#else
    err = bloom_init(ppbloom + PING, entries, e);
    if (err)
        return err;

    err = bloom_init(ppbloom + PONG, entries, e);
    if (err)
        return err;
#endif

    bloom_count[PING] = 0;
    bloom_count[PONG] = 0;

    current = PING;

    return 0;
}

static void
ppbloom_count_insert(void)
{
    bloom_count[current]++;
    if (bloom_count[current] >= entries) {
        bloom_count[current] = 0;
        current = current == PING ? PONG : PING;
#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
        memset(ppbloom[current], 0, bytes);
#else
        bloom_reset(ppbloom + current);
#endif
    }
}

#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
ppbloom_hash_t
ppbloom_hash(const void *buffer, int len)
{
    uint32_t first = murmurhash2(buffer, len, 0x9747b28c);
    return (ppbloom_hash_t){ first, murmurhash2(buffer, len, first) };
}

static inline uint32_t
ppbloom_bit_index(uint32_t value)
{
#ifdef SS_TUNNEL_BLOOM_FAST_INDEX
    /* For a 32-bit dividend and divisor, the low product with the
     * reciprocal yields the exact remainder via a multiply-high. */
    uint64_t low_product = bit_index_multiplier * value;
    return (uint32_t)(((unsigned __int128)low_product * bits) >> 64);
#else
    return value % bits;
#endif
}

static int
ppbloom_match(const unsigned char *filter, ppbloom_hash_t hash)
{
    if (filter == NULL)
        return -1;

    uint32_t value = hash.first;
    for (uint32_t i = 0; i < hashes; i++, value += hash.step) {
        uint32_t bit = ppbloom_bit_index(value);
        if ((filter[bit >> 3] & (1U << (bit & 7))) == 0)
            return 0;
    }
    return 1;
}

int
ppbloom_check_hash(ppbloom_hash_t hash)
{
    int result = ppbloom_match(ppbloom[PING], hash);
    return result ? result : ppbloom_match(ppbloom[PONG], hash);
}

int
ppbloom_add_hash(ppbloom_hash_t hash)
{
    unsigned char *filter = ppbloom[current];
    if (filter == NULL)
        return -1;

    uint32_t value = hash.first;
    for (uint32_t i = 0; i < hashes; i++, value += hash.step) {
        uint32_t bit = ppbloom_bit_index(value);
        filter[bit >> 3] |= 1U << (bit & 7);
    }
    ppbloom_count_insert();
    return 0;
}
#endif

int
ppbloom_check(const void *buffer, int len)
{
#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
    return ppbloom_check_hash(ppbloom_hash(buffer, len));
#else
    int ret;

    ret = bloom_check(ppbloom + PING, buffer, len);
    if (ret)
        return ret;

    ret = bloom_check(ppbloom + PONG, buffer, len);
    if (ret)
        return ret;

    return 0;
#endif
}

int
ppbloom_add(const void *buffer, int len)
{
#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
    return ppbloom_add_hash(ppbloom_hash(buffer, len));
#else
    int err;
    err = bloom_add(ppbloom + current, buffer, len);
    if (err == -1)
        return err;

    ppbloom_count_insert();
    return 0;
#endif
}

void
ppbloom_free()
{
#ifdef SS_TUNNEL_BLOOM_HASH_REUSE
    for (int i = PING; i <= PONG; i++) {
        ss_free(ppbloom[i]);
        ppbloom[i] = NULL;
    }
#else
    bloom_free(ppbloom + PING);
    bloom_free(ppbloom + PONG);
#endif
}
