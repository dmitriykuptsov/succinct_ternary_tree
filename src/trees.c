#include "trees.h"
#include "rank.h"

#include <stdlib.h>
#include <string.h>

typedef struct BinaryNode {
    const char *key;
    struct BinaryNode *left, *right;
} BinaryNode;

struct BST {
    BinaryNode *nodes, *root;
    char *strings;
    size_t count, bytes;
};

typedef struct TernaryNode {
    struct TernaryNode *child[3];
    unsigned char label;
    bool terminal;
} TernaryNode;

struct TST {
    TernaryNode *nodes;
    size_t count;
};

struct Succinct {
    BitVector topology, starts;
    uint8_t *terminals, *labels, *alphabet;
    size_t label_bytes, symbols;
};

static bool valid_keys(char *const keys[], size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (!keys || !keys[i] || !*keys[i] ||
            (i && strcmp(keys[i - 1], keys[i]) >= 0)) return false;
    }
    return true;
}

static BinaryNode *link_bst(BinaryNode *nodes, size_t lo, size_t hi) {
    if (lo == hi) return NULL;
    size_t mid = lo + (hi - lo) / 2;
    BinaryNode *node = &nodes[mid];
    node->left = link_bst(nodes, lo, mid);
    node->right = link_bst(nodes, mid + 1, hi);
    return node;
}

BST *bst_build(char *const keys[], size_t count) {
    if (!valid_keys(keys, count)) return NULL;
    BST *tree = calloc(1, sizeof *tree);
    if (!tree || !count) return tree;
    for (size_t i = 0; i < count; ++i) {
        size_t bytes = strlen(keys[i]) + 1;
        if (bytes > SIZE_MAX - tree->bytes) {
            bst_free(tree);
            return NULL;
        }
        tree->bytes += bytes;
    }
    tree->nodes = calloc(count, sizeof *tree->nodes);
    tree->strings = malloc(tree->bytes);
    if (!tree->nodes || !tree->strings) {
        bst_free(tree);
        return NULL;
    }
    tree->count = count;
    char *p = tree->strings;
    for (size_t i = 0; i < count; ++i) {
        tree->nodes[i].key = p;
        size_t bytes = strlen(keys[i]) + 1;
        memcpy(p, keys[i], bytes);
        p += bytes;
    }
    tree->root = link_bst(tree->nodes, 0, count);
    return tree;
}

bool bst_contains(const BST *tree, const char *key) {
    const BinaryNode *p = tree->root;
    while (p) {
        int cmp = strcmp(key, p->key);
        if (cmp == 0) return true;
        p = cmp < 0 ? p->left : p->right;
    }
    return false;
}

void bst_free(BST *tree) {
    if (!tree) return;
    free(tree->strings);
    free(tree->nodes);
    free(tree);
}

static unsigned branch(unsigned char ch, unsigned char label) {
    return ch < label ? 0u : ch == label ? 1u : 2u;
}

/* Median-first insertion bounds recursion by log(key count). Traversal
 * within a key is iterative even for very long common prefixes. */
static void insert_range(TST *tree, char *const keys[], size_t lo, size_t hi) {
    if (lo == hi) return;
    size_t mid = lo + (hi - lo) / 2;
    const unsigned char *s = (const unsigned char *)keys[mid];
    TernaryNode *p = tree->nodes;
    if (tree->count == 0) {
        p->label = *s;
        ++tree->count;
    }
    for (;;) {
        unsigned c = branch(*s, p->label);
        if (c == 1 && !*++s) {
            p->terminal = true;
            break;
        }
        if (!p->child[c]) {
            p->child[c] = &tree->nodes[tree->count++];
            p->child[c]->label = *s;
        }
        p = p->child[c];
    }
    insert_range(tree, keys, lo, mid);
    insert_range(tree, keys, mid + 1, hi);
}

TST *tst_build(char *const keys[], size_t count) {
    if (!valid_keys(keys, count)) return NULL;
    /* Each distinct nonempty prefix contributes exactly one real node. */
    size_t capacity = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t common = 0;
        if (i) while (keys[i][common] == keys[i - 1][common]) ++common;
        size_t extra = strlen(keys[i] + common);
        if (extra > SIZE_MAX - capacity) return NULL;
        capacity += extra;
    }
    TST *tree = calloc(1, sizeof *tree);
    if (!tree || !count) return tree;
    tree->nodes = calloc(capacity, sizeof *tree->nodes);
    if (!tree->nodes) {
        free(tree);
        return NULL;
    }
    insert_range(tree, keys, 0, count);
    return tree;
}

bool tst_contains(const TST *tree, const char *key) {
    const unsigned char *s = (const unsigned char *)key;
    const TernaryNode *p = tree->nodes;
    while (p && *s) {
        unsigned c = branch(*s, p->label);
        if (c == 1 && !*++s) return p->terminal;
        p = p->child[c];
    }
    return false;
}

void tst_free(TST *tree) {
    if (!tree) return;
    free(tree->nodes);
    free(tree);
}

size_t tst_nodes(const TST *tree) { return tree->count; }

/* Dense code of the j-th most frequent byte = binary(j+2) without
 * its leading one. Ties are broken by ascending unsigned byte value. */
typedef struct {
    unsigned value, length;
} Code;

static bool prepare_dense(Succinct *tree, const TST *source, unsigned width,
                          Code codes[256]) {
    size_t freq[256] = {0}, bits = 0;
    for (size_t i = 0; i < source->count; ++i) ++freq[source->nodes[i].label];
    for (unsigned ch = 0; ch < 256; ++ch) tree->symbols += (freq[ch] != 0);
    if (tree->symbols) {
        tree->alphabet = malloc(tree->symbols);
        if (!tree->alphabet) return false;
    }
    for (unsigned j = 0; j < tree->symbols; ++j) {
        unsigned ch = 0;
        for (unsigned k = 1; k < 256; ++k)
            if (freq[k] > freq[ch]) ch = k;
        tree->alphabet[j] = (uint8_t)ch;
        unsigned len = 1;
        while ((2u << len) <= j + 2) ++len;
        codes[ch] = (Code){j + 2 - (1u << len), len};
        if (freq[ch] > (SIZE_MAX - 1 - bits) / len) return false;
        bits += freq[ch] * len;
        freq[ch] = 0;
    }
    tree->label_bytes = byte_count(bits);
    /* The extra one marks the exclusive end of the very last code. */
    if (!bv_init(&tree->starts, bits + 1, width)) return false;
    set_bit(tree->starts.data, bits);
    return true;
}

Succinct *succinct_build(const TST *source, unsigned word_bits, bool dense) {
    if (!source || source->count > (SIZE_MAX - 1) / 3) return NULL;
    const size_t n = source->count;
    Succinct *tree = calloc(1, sizeof *tree);
    if (!tree) return NULL;
    Code codes[256] = {0};
    if (!bv_init(&tree->topology, 3 * n + 1, word_bits)) goto fail;
    if (dense) {
        if (!prepare_dense(tree, source, word_bits, codes)) goto fail;
    } else {
        tree->label_bytes = n;
    }
    if (!n) {
        bv_index(&tree->topology);
        if (dense) bv_index(&tree->starts);
        return tree;
    }
    tree->terminals = calloc(byte_count(n), 1);
    tree->labels = calloc(tree->label_bytes, 1);
    if (!tree->terminals || !tree->labels) goto fail;
    const TernaryNode **queue = calloc(n, sizeof *queue);
    if (!queue) goto fail;
    queue[0] = source->nodes;
    set_bit(tree->topology.data, 0);
    size_t tail = 1, offset = 0;
    for (size_t j = 0; j < tail; ++j) {
        const TernaryNode *p = queue[j];
        if (p->terminal) set_bit(tree->terminals, j);
        if (dense) {
            Code code = codes[p->label];
            set_bit(tree->starts.data, offset);
            for (unsigned b = code.length; b; --b, ++offset)
                if ((code.value >> (b - 1)) & 1u) set_bit(tree->labels, offset);
        } else {
            tree->labels[j] = p->label;
        }
        for (unsigned c = 0; c < 3; ++c) {
            if (!p->child[c]) continue;
            set_bit(tree->topology.data, 1 + 3 * j + c);
            queue[tail++] = p->child[c];
        }
    }
    free(queue);
    bv_index(&tree->topology);
    if (dense) bv_index(&tree->starts);
    return tree;
fail:
    succinct_free(tree);
    return NULL;
}

static unsigned char label_at(const Succinct *tree, size_t j) {
    if (!tree->starts.data) return tree->labels[j];
    size_t start = select1(&tree->starts, j);
    size_t end = select1(&tree->starts, j + 1);
    unsigned code = 1;
    for (size_t i = start; i < end; ++i)
        code = (code << 1) | bit(tree->labels, i);
    return tree->alphabet[code - 2];
}

bool succinct_contains(const Succinct *tree, const char *key) {
    const unsigned char *s = (const unsigned char *)key;
    size_t slot = 0;
    while (*s && bit(tree->topology.data, slot)) {
        size_t j = rank1(&tree->topology, slot) - 1;
        unsigned c = branch(*s, label_at(tree, j));
        if (c == 1 && !*++s) return bit(tree->terminals, j);
        slot = 1 + 3 * j + c;
    }
    return false;
}

void succinct_free(Succinct *tree) {
    if (!tree) return;
    bv_free(&tree->topology);
    bv_free(&tree->starts);
    free(tree->labels);
    free(tree->alphabet);
    free(tree->terminals);
    free(tree);
}

Space bst_space(const BST *tree) {
    return (Space){.header = sizeof *tree, .nodes = tree->count * sizeof *tree->nodes,
                   .labels = tree->bytes};
}

Space tst_space(const TST *tree) {
    return (Space){.header = sizeof *tree, .nodes = tree->count * sizeof *tree->nodes};
}

Space succinct_space(const Succinct *tree) {
    return (Space){
        .header = sizeof *tree, .labels = tree->label_bytes,
        .terminals = byte_count(tree->topology.ones),
        .topology = byte_count(tree->topology.length),
        .topology_index = bv_index_bytes(&tree->topology),
        .delimiters = byte_count(tree->starts.length),
        .delimiter_index = tree->starts.data ? bv_index_bytes(&tree->starts) : 0,
        .alphabet = tree->symbols
    };
}

size_t total_bytes(Space s) {
    return s.header + s.nodes + s.labels + s.terminals + s.topology +
           s.topology_index + s.delimiters + s.delimiter_index + s.alphabet;
}
