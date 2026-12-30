#ifndef SUCCINCT_RANK_H
#define SUCCINCT_RANK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Packed bits, LSB first within a byte. Build the index after setting bits. */
typedef struct {
    size_t length, ones;
    unsigned word_bits;
    uint8_t *data, *sub;
    void *super;
} BitVector;

static inline size_t byte_count(size_t bits) {
    return bits / 8 + (bits % 8 != 0);
}

static inline void set_bit(uint8_t *data, size_t pos) {
    data[pos / 8] |= (uint8_t)(1u << (pos % 8));
}

static inline bool bit(const uint8_t *data, size_t pos) {
    return (data[pos / 8] >> (pos % 8)) & 1u;
}

bool bv_init(BitVector *v, size_t length, unsigned word_bits);
void bv_index(BitVector *v);
void bv_free(BitVector *v);
size_t bv_index_bytes(const BitVector *v);

/* Inclusive ranks at 0-based positions, 0-based occurrence for select.
 * All three return SIZE_MAX for an out-of-range request. */
size_t rank1(const BitVector *v, size_t pos);
size_t rank0(const BitVector *v, size_t pos);
size_t select1(const BitVector *v, size_t occurrence);

#endif
