#include "rank.h"

#include <stdlib.h>

static size_t words(const BitVector *v) {
    return v->length / v->word_bits + (v->length % v->word_bits != 0);
}

size_t bv_index_bytes(const BitVector *v) {
    return words(v) * (v->word_bits / 8) + byte_count(v->length);
}

void bv_free(BitVector *v) {
    free(v->data);
    free(v->sub);
    free(v->super);
    *v = (BitVector){0};
}

bool bv_init(BitVector *v, size_t length, unsigned word_bits) {
    *v = (BitVector){.length = length, .word_bits = word_bits};
    if ((word_bits != 32 && word_bits != 64) ||
        (word_bits == 32 && length > UINT32_MAX)) return false;
    if (!length) return true;
    v->data = calloc(byte_count(length), 1);
    v->sub = malloc(byte_count(length));
    v->super = calloc(words(v), word_bits / 8);
    if (v->data && v->sub && v->super) return true;
    bv_free(v);
    return false;
}

static unsigned popcount8(unsigned x) {
    x -= (x >> 1) & 0x55u;
    x = (x & 0x33u) + ((x >> 2) & 0x33u);
    return (x + (x >> 4)) & 0x0fu;
}

/* Both directories count ones strictly before the start of a block. */
void bv_index(BitVector *v) {
    size_t base = 0, total = 0;
    unsigned width = v->word_bits / 8;
    for (size_t b = 0; b < byte_count(v->length); ++b) {
        if (b % width == 0) {
            base = total;
            if (width == 4) ((uint32_t *)v->super)[b / width] = (uint32_t)base;
            else ((uint64_t *)v->super)[b / width] = base;
        }
        v->sub[b] = (uint8_t)(total - base);
        total += popcount8(v->data[b]);
    }
    v->ones = total;
}

static inline size_t prefix(const BitVector *v, size_t w) {
    if (v->word_bits == 32) return ((const uint32_t *)v->super)[w];
    return (size_t)((const uint64_t *)v->super)[w];
}

size_t rank1(const BitVector *v, size_t pos) {
    if (pos >= v->length) return SIZE_MAX;
    unsigned mask = (2u << (pos % 8)) - 1;
    return prefix(v, pos / v->word_bits) + v->sub[pos / 8] +
           popcount8(v->data[pos / 8] & mask);
}

size_t rank0(const BitVector *v, size_t pos) {
    return pos < v->length ? pos + 1 - rank1(v, pos) : SIZE_MAX;
}

size_t select1(const BitVector *v, size_t occurrence) {
    if (occurrence >= v->ones) return SIZE_MAX;
    /* Binary search the sampled ranks. Equal prefixes can span empty words. */
    size_t lo = 0, hi = words(v);
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (prefix(v, mid) <= occurrence) lo = mid;
        else hi = mid;
    }
    occurrence -= prefix(v, lo);
    size_t b = lo * (v->word_bits / 8);
    size_t end = b + v->word_bits / 8;
    if (end > byte_count(v->length)) end = byte_count(v->length);
    while (b + 1 < end && v->sub[b + 1] <= occurrence) ++b;
    occurrence -= v->sub[b];
    unsigned x = v->data[b];
    while (occurrence) {
        x &= x - 1;
        --occurrence;
    }
    size_t pos = 8 * b;
    while (!(x & 1u)) {
        x >>= 1;
        ++pos;
    }
    return pos;
}
