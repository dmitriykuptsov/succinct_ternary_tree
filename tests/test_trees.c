#include "rank.h"
#include "trees.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

static void test_bits(unsigned width) {
    BitVector v;
    CHECK(!bv_init(&v, 1, 16));
    for (size_t n = 0; n <= 275; ++n) {
        for (int pattern = 0; pattern < 5; ++pattern) {
            CHECK(bv_init(&v, n, width));
            for (size_t i = 0; i < n; ++i) {
                if (pattern == 1 || (pattern == 2 && i % 2) ||
                    (pattern == 3 && i + 1 == n) ||
                    (pattern == 4 && (i * 71 + 5) % 13 < 5)) set_bit(v.data, i);
            }
            bv_index(&v);
            size_t ones = 0;
            for (size_t i = 0; i < n; ++i) {
                if (bit(v.data, i)) {
                    CHECK(select1(&v, ones) == i);
                    ++ones;
                }
                CHECK(rank1(&v, i) == ones);
                CHECK(rank0(&v, i) == i + 1 - ones);
            }
            CHECK(v.ones == ones);
            CHECK(rank1(&v, n) == SIZE_MAX);
            CHECK(rank0(&v, n) == SIZE_MAX);
            CHECK(select1(&v, ones) == SIZE_MAX);
            CHECK(bv_index_bytes(&v) == byte_count(n) +
                  ((n + width - 1) / width) * (width / 8));
            bv_free(&v);
        }
    }
}

static void check_set(char **keys, size_t n, char **queries, size_t count, unsigned width) {
    BST *bst = bst_build(keys, n);
    TST *tst = tst_build(keys, n);
    Succinct *plain = succinct_build(tst, width, false);
    Succinct *dense = succinct_build(tst, width, true);
    CHECK(bst && tst && plain && dense);
    size_t nodes = tst_nodes(tst);
    Space a = succinct_space(plain), b = succinct_space(dense);
    CHECK(a.topology == byte_count(3 * nodes + 1));
    CHECK(a.terminals == byte_count(nodes) && a.labels == nodes);
    CHECK(!a.delimiters && !a.delimiter_index && !a.alphabet);
    CHECK(b.topology == a.topology && b.topology_index == a.topology_index);
    CHECK(b.delimiters && b.delimiter_index && b.terminals == a.terminals);
    for (size_t i = 0; i < count; ++i) {
        char *q = queries[i];
        bool expected = false;
        for (size_t k = 0; k < n; ++k)
            if (!strcmp(q, keys[k])) expected = true;
        CHECK(bst_contains(bst, q) == expected);
        CHECK(tst_contains(tst, q) == expected);
        CHECK(succinct_contains(plain, q) == expected);
        CHECK(succinct_contains(dense, q) == expected);
    }
    bst_free(bst);
    tst_free(tst);
    for (size_t i = 0; i < n; ++i) {
        CHECK(succinct_contains(plain, keys[i]));
        CHECK(succinct_contains(dense, keys[i]));
    }
    succinct_free(plain);
    succinct_free(dense);
}

static void test_sets(unsigned width) {
    char *paper[] = {"shock", "stock", "tee", "tree", "way"};
    char *queries[] = {"", "shock", "shoc", "stock", "tee", "tree", "way", "ways", "tea", "Tree"};
    check_set(paper, 5, queries, 10, width);
    char *universe[] = {"a", "aa", "ab", "b", "ba", "bb"};
    char *probes[] = {"", "a", "aa", "ab", "b", "ba", "bb", "aaa", "abc", "z"};
    for (unsigned mask = 0; mask < 64; ++mask) {
        char *keys[6];
        size_t n = 0;
        for (unsigned i = 0; i < 6; ++i)
            if ((mask >> i) & 1u) keys[n++] = universe[i];
        check_set(keys, n, probes, 10, width);
    }

    /* Exercise the longest possible code, all non-NUL bytes, and tied counts. */
    char bytes[255][2] = {{0}};
    char *all[255];
    for (unsigned i = 0; i < 255; ++i) {
        bytes[i][0] = (char)(i + 1);
        all[i] = bytes[i];
    }
    check_set(all, 255, all, 255, width);

    char long_word[10001];
    memset(long_word, 'a', sizeof long_word - 1);
    long_word[sizeof long_word - 1] = 0;
    char *single[] = {long_word};
    TST *tst = tst_build(single, 1);
    CHECK(tst && tst_nodes(tst) == 10000);
    Succinct *dense = succinct_build(tst, width, true);
    CHECK(dense);
    Space s = succinct_space(dense);
    CHECK(s.labels == 1250 && s.delimiters == 1251 && s.alphabet == 1);
    Succinct *plain = succinct_build(tst, width, false);
    CHECK(plain && total_bytes(s) < total_bytes(succinct_space(plain)));
    succinct_free(plain);
    long_word[0] = 'b';
    CHECK(!tst_contains(tst, long_word));
    CHECK(!succinct_contains(dense, long_word));
    long_word[0] = 'a';
    CHECK(succinct_contains(dense, long_word));
    CHECK(!succinct_contains(dense, long_word + 1));
    CHECK(!succinct_build(tst, 16, false));
    succinct_free(dense);
    tst_free(tst);
}

int main(void) {
    char *bad[] = {"b", "a", "a", ""};
    CHECK(!bst_build(bad, 2) && !tst_build(bad, 2));
    CHECK(!bst_build(bad + 1, 2) && !tst_build(bad + 1, 2));
    CHECK(!bst_build(bad + 3, 1) && !tst_build(bad + 3, 1));
    CHECK(!succinct_build(NULL, 64, true));
    for (unsigned width = 32; width <= 64; width *= 2) {
        test_bits(width);
        test_sets(width);
    }
    puts("rank/select and dictionary tests passed");
    return 0;
}
