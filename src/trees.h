#ifndef SUCCINCT_TREES_H
#define SUCCINCT_TREES_H

#include <stdbool.h>
#include <stddef.h>

typedef struct BST BST;
typedef struct TST TST;
typedef struct Succinct Succinct;

/* Input keys must be nonempty, unique and in strcmp order. Builders return
 * NULL on invalid input or allocation failure. Each tree owns all its data. */
BST *bst_build(char *const keys[], size_t count);
TST *tst_build(char *const keys[], size_t count);
Succinct *succinct_build(const TST *source, unsigned word_bits, bool dense);

bool bst_contains(const BST *tree, const char *key);
bool tst_contains(const TST *tree, const char *key);
bool succinct_contains(const Succinct *tree, const char *key);

void bst_free(BST *tree);
void tst_free(TST *tree);
void succinct_free(Succinct *tree);

/* Retained buffer sizes in bytes, including the owning struct. */
typedef struct {
    size_t header, nodes, labels, terminals, topology, topology_index;
    size_t delimiters, delimiter_index, alphabet;
} Space;

Space bst_space(const BST *tree);
Space tst_space(const TST *tree);
Space succinct_space(const Succinct *tree);
size_t total_bytes(Space s);
size_t tst_nodes(const TST *tree);

#endif
