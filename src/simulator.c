#define _POSIX_C_SOURCE 200809L
#include "trees.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    char **items;
    size_t count, capacity;
} Strings;

typedef struct {
    const char *dict, *queries, *lookup;
    size_t size, rounds;
    uint64_t seed;
    unsigned word_bits;
    bool csv;
} Options;

static void fail(const char *message) {
    fprintf(stderr, "simulator: %s\n", message);
    exit(EXIT_FAILURE);
}

static void usage(void) {
    puts("Usage: ./simulator [options]\n"
         "  --dict FILE      One key per line (default: generated lowercase keys)\n"
         "  --size N         Sample N unique keys (default: full file or 16384 generated)\n"
         "  --seed N         Sampling and shuffle seed (default: 42)\n"
         "  --rounds N       Timed passes after verification (default: 5)\n"
         "  --word-bits N    32 or 64 bits per rank superblock and counter (default: 64)\n"
         "  --queries FILE   Benchmark these queries instead of all dictionary keys\n"
         "  --lookup WORD    Show one membership result per tree instead of timing\n"
         "  --csv            Write one row per variant per round to standard output");
}

static uint64_t number(const char *s) {
    char *end;
    errno = 0;
    uintmax_t n = strtoumax(s, &end, 10);
    if (errno || *s < '0' || *s > '9' || *end || n > UINT64_MAX)
        fail("expected a nonnegative decimal integer");
    return (uint64_t)n;
}

static Options parse(int argc, char **argv) {
    Options o = {.rounds = 5, .seed = 42, .word_bits = 64};
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--help") || !strcmp(arg, "-h")) {
            usage();
            exit(EXIT_SUCCESS);
        }
        if (!strcmp(arg, "--csv")) {
            o.csv = true;
            continue;
        }
        if (++i == argc) fail("missing option value (see --help)");
        const char *val = argv[i];
        if (!strcmp(arg, "--dict")) o.dict = val;
        else if (!strcmp(arg, "--queries")) o.queries = val;
        else if (!strcmp(arg, "--lookup")) o.lookup = val;
        else if (!strcmp(arg, "--seed")) o.seed = number(val);
        else if (!strcmp(arg, "--word-bits")) {
            uint64_t n = number(val);
            if (n != 32 && n != 64) fail("--word-bits must be 32 or 64");
            o.word_bits = (unsigned)n;
        } else if (!strcmp(arg, "--size") || !strcmp(arg, "--rounds")) {
            uint64_t n = number(val);
            if (!n || n > SIZE_MAX / sizeof(double)) fail("invalid size or round count");
            if (!strcmp(arg, "--size")) o.size = (size_t)n;
            else o.rounds = (size_t)n;
        } else fail("unknown option (see --help)");
    }
    if (o.lookup && (o.queries || o.csv)) fail("--lookup excludes --queries and --csv");
    if (!o.size && !o.dict) o.size = 16384;
    return o;
}

/* SplitMix64 and Fisher-Yates give the same order across C libraries. */
static uint64_t random64(uint64_t *state) {
    uint64_t x = (*state += UINT64_C(0x9e3779b97f4a7c15));
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

static void shuffle(char **items, size_t n, uint64_t *state) {
    while (n > 1) {
        size_t j = (size_t)(random64(state) % n);
        char *tmp = items[--n];
        items[n] = items[j];
        items[j] = tmp;
    }
}

static void push(Strings *list, const char *s) {
    if (list->count == list->capacity) {
        if (list->capacity > SIZE_MAX / 2 / sizeof(char *)) fail("too many strings");
        list->capacity = list->capacity ? list->capacity * 2 : 256;
        list->items = realloc(list->items, list->capacity * sizeof(char *));
        if (!list->items) fail("out of memory");
    }
    char *copy = strdup(s);
    if (!copy) fail("out of memory");
    list->items[list->count++] = copy;
}

static void release(Strings list) {
    for (size_t i = 0; i < list.count; ++i) free(list.items[i]);
    free(list.items);
}

static Strings load_file(const char *path, bool keep_empty) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    Strings list = {0};
    char *line = NULL;
    size_t capacity = 0;
    ssize_t n;
    while ((n = getline(&line, &capacity, file)) >= 0) {
        if (memchr(line, 0, (size_t)n)) fail("embedded NUL in input file");
        if (n && line[n - 1] == '\n') line[--n] = 0;
        if (n && line[n - 1] == '\r') line[--n] = 0;
        if (n || keep_empty) push(&list, line);
    }
    if (!feof(file) || ferror(file)) fail("input read failed");
    free(line);
    fclose(file);
    if (!list.count) fail("input has no usable lines");
    return list;
}

static int compare_keys(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void sort_unique(Strings *list) {
    qsort(list->items, list->count, sizeof(char *), compare_keys);
    size_t kept = 0;
    for (size_t i = 0; i < list->count; ++i) {
        char *key = list->items[i];
        if (kept && !strcmp(list->items[kept - 1], key)) free(key);
        else list->items[kept++] = key;
    }
    list->count = kept;
}

static Strings dictionary(Options o) {
    Strings keys = {0};
    uint64_t state = o.seed;
    if (!o.dict) {
        do {
            while (keys.count < o.size) {
                char word[13];
                size_t length = 6 + (size_t)(random64(&state) % 7);
                for (size_t i = 0; i < length; ++i)
                    word[i] = (char)('a' + random64(&state) % 26);
                word[length] = 0;
                push(&keys, word);
            }
            sort_unique(&keys);
        } while (keys.count < o.size);
    } else {
        keys = load_file(o.dict, false);
        sort_unique(&keys);
        if (o.size > keys.count) fail("requested more unique keys than available");
        if (o.size && o.size < keys.count) {
            shuffle(keys.items, keys.count, &state);
            while (keys.count > o.size) free(keys.items[--keys.count]);
            qsort(keys.items, keys.count, sizeof(char *), compare_keys);
        }
    }
    return keys;
}

enum Variant { BINARY, TERNARY, PLAIN, DENSE, VARIANTS };
static const char *names[] = {"binary", "ternary", "succinct", "dense"};

typedef struct {
    BST *bst;
    TST *tst;
    Succinct *plain, *dense;
    Space space[VARIANTS];
} Trees;

static Trees build(Strings keys, unsigned word_bits) {
    Trees t = {0};
    t.bst = bst_build(keys.items, keys.count);
    t.tst = tst_build(keys.items, keys.count);
    t.plain = succinct_build(t.tst, word_bits, false);
    t.dense = succinct_build(t.tst, word_bits, true);
    if (!t.bst || !t.tst || !t.plain || !t.dense)
        fail("cannot build indexes (check memory and rank counter width)");
    t.space[BINARY] = bst_space(t.bst);
    t.space[TERNARY] = tst_space(t.tst);
    t.space[PLAIN] = succinct_space(t.plain);
    t.space[DENSE] = succinct_space(t.dense);
    return t;
}

static bool contains(const Trees *t, int variant, const char *q) {
    switch (variant) {
    case BINARY: return bst_contains(t->bst, q);
    case TERNARY: return tst_contains(t->tst, q);
    case PLAIN: return succinct_contains(t->plain, q);
    default: return succinct_contains(t->dense, q);
    }
}

static bool verify(const Trees *t, Strings keys, char *q, bool print) {
    bool expected = bsearch(&q, keys.items, keys.count, sizeof(char *), compare_keys) != NULL;
    for (int v = 0; v < VARIANTS; ++v) {
        bool actual = contains(t, v, q);
        if (actual != expected) {
            fprintf(stderr, "verification failed for %s, query '%s'\n", names[v], q);
            exit(EXIT_FAILURE);
        }
        if (print) printf("%-10s %s\n", names[v], actual ? "found" : "absent");
    }
    return expected;
}

static int compare_times(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void summary(const Trees *t, double *times[], size_t rounds) {
    printf("%-10s %12s %10s %12s %12s %12s\n",
           "variant", "bytes", "TST/bytes", "mean_us", "median_us", "p95_us");
    for (int v = 0; v < VARIANTS; ++v) {
        double *a = times[v], sum = 0;
        for (size_t i = 0; i < rounds; ++i) sum += a[i];
        qsort(a, rounds, sizeof *a, compare_times);
        double median = (a[(rounds - 1) / 2] + a[rounds / 2]) / 2;
        size_t bytes = total_bytes(t->space[v]);
        printf("%-10s %12zu %9.2fx %12.6f %12.6f %12.6f\n", names[v], bytes,
               (double)total_bytes(t->space[TERNARY]) / (double)bytes,
               sum / (double)rounds, median, a[rounds - rounds / 20 - 1]);
    }
}

static void benchmark(const Trees *t, Options o, Strings keys, Strings queries) {
    size_t expected = 0;
    for (size_t i = 0; i < queries.count; ++i)
        expected += verify(t, keys, queries.items[i], false);
    /* Shuffle a private pointer array. The oracle's keys remain sorted. */
    char **order = malloc(queries.count * sizeof *order);
    if (!order) fail("out of memory");
    memcpy(order, queries.items, queries.count * sizeof *order);
    double *times[VARIANTS] = {0};
    if (!o.csv) {
        for (int v = 0; v < VARIANTS; ++v) {
            times[v] = calloc(o.rounds, sizeof(double));
            if (!times[v]) fail("out of memory");
        }
        printf("keys=%zu tst_nodes=%zu queries=%zu hits=%zu rounds=%zu "
               "seed=%" PRIu64 " word_bits=%u pointer_bits=%zu\n",
               keys.count, tst_nodes(t->tst), queries.count, expected, o.rounds,
               o.seed, o.word_bits, sizeof(void *) * 8);
    } else {
        puts("keys,tst_nodes,queries,hits,seed,word_bits,pointer_bits,round,position,"
             "variant,elapsed_ns,bytes,header,nodes,labels,terminals,topology,"
             "topology_index,delimiters,delimiter_index,alphabet");
    }
    bool below_resolution = false;
    uint64_t state = o.seed ^ UINT64_C(0x4a39b70d8e3d23f1);
    for (size_t r = 0; r < o.rounds; ++r) {
        shuffle(order, queries.count, &state);
        for (size_t k = 0; k < VARIANTS; ++k) {
            int v = (int)((r + k) % VARIANTS);
            struct timespec start, end;
            size_t hits = 0;
            if (clock_gettime(CLOCK_MONOTONIC, &start)) fail("cannot read clock");
            for (size_t i = 0; i < queries.count; ++i)
                hits += contains(t, v, order[i]);
            if (clock_gettime(CLOCK_MONOTONIC, &end)) fail("cannot read clock");
            if (hits != expected) fail("incorrect timed hit count");
            int64_t ns = (int64_t)(end.tv_sec - start.tv_sec) * INT64_C(1000000000)
                         + end.tv_nsec - start.tv_nsec;
            if (ns == 0) below_resolution = true;
            Space s = t->space[v];
            if (o.csv) {
                printf("%zu,%zu,%zu,%zu,%" PRIu64 ",%u,%zu,%zu,%zu,%s,%" PRId64
                       ",%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
                       keys.count, tst_nodes(t->tst), queries.count, hits, o.seed,
                       o.word_bits, sizeof(void *) * 8, r + 1, k + 1, names[v], ns,
                       total_bytes(s), s.header, s.nodes, s.labels, s.terminals,
                       s.topology, s.topology_index, s.delimiters, s.delimiter_index, s.alphabet);
            } else times[v][r] = (double)ns / (1000.0 * (double)queries.count);
        }
    }
    if (below_resolution)
        fputs("Warning: some passes took less than one clock tick. "
              "Use a larger query set for timings.\n", stderr);
    if (!o.csv) summary(t, times, o.rounds);
    for (int v = 0; v < VARIANTS; ++v) free(times[v]);
    free(order);
}

int main(int argc, char **argv) {
    Options o = parse(argc, argv);
    Strings keys = dictionary(o);
    Trees trees = build(keys, o.word_bits);
    if (o.lookup) verify(&trees, keys, (char *)o.lookup, true);
    else {
        Strings queries = o.queries ? load_file(o.queries, true) : keys;
        benchmark(&trees, o, keys, queries);
        if (o.queries) release(queries);
    }
    succinct_free(trees.dense);
    succinct_free(trees.plain);
    tst_free(trees.tst);
    bst_free(trees.bst);
    release(keys);
    return 0;
}
