# Publication review

**Decision — major revision. Hold submission of the current [manuscript](succinct.pdf).** The C experiments support a practical space–time tradeoff. The paper's strongest claims about compression and speed do not follow from its table, and the encoding needs a precise definition before readers can implement it. The [benchmark report](benchmark-report.pdf) and [raw results](results/) document an independent reconstruction.

## What the evidence supports

For the two dictionary sizes in Section IV, a plain byte per label was the best of the two packed representations on the sampled English words. The packed tree retained about 7% of the pointer ternary tree's storage. Its mean lookup took 1.76–1.81 times as long using 64-bit rank counters. A regular ternary search tree was fastest on both samples. The packed version also used less space than the balanced binary tree. Which one searched faster depended on size.

| Word-list keys | Tree | Retained bytes | Mean μs/query | Median μs/query | p95 μs/query |
|---:|---|---:|---:|---:|---:|
| 16,384 | Balanced binary | 566,803 | 0.1841 | 0.1785 | 0.1965 |
| | Pointer ternary | 2,917,232 | 0.1111 | 0.0927 | 0.1224 |
| | Packed, byte labels | 205,261 | 0.2016 | 0.1990 | 0.2191 |
| | Packed, dense labels | 223,200 | 1.7839 | 1.7643 | 1.9050 |
| 131,072 | Balanced binary | 4,531,041 | 0.3317 | 0.3269 | 0.3658 |
| | Pointer ternary | 16,254,256 | 0.1511 | 0.1454 | 0.1600 |
| | Packed, byte labels | 1,143,015 | 0.2654 | 0.2648 | 0.2729 |
| | Packed, dense labels | 1,235,172 | 2.3857 | 2.3595 | 2.5314 |

Each row summarizes 100 shuffled passes of successful queries. The statistics describe variation across round averages. One small-set pointer-tree pass reached 1.66 μs/query, which raised its mean. Ratios of medians for byte-label versus pointer ternary were 2.15 and 1.82. The [small](results/words-16384-64.csv) and [large](results/words-131072-64.csv) traces retain every pass. These repeated measurements on one machine do not establish general hardware performance.

### Why compressing labels can cost space

Let N count real character nodes and H count the bits of the dense code stream. Here each indexed bit vector of length L requires approximately 3L bits, including the vector itself, a byte counter per byte, and a word counter per word. Both packed variants pay for topology and word endings. Their distinguishing costs are 8N bits for byte labels versus roughly 4H bits for the dense stream, delimiter bitmap and both delimiter directories, plus a small alphabet table and rounding. **Dense labels need less than about two code bits per node to save space in this implementation.**

On 131,072 words, the codes used 150,011 bytes in place of 507,945 label bytes. The delimiter vector, its two directories and the alphabet added 450,091 bytes. Overall storage grew by 92,157 bytes (8.1%). On 16,384 words it grew by 8.7%. On [all 14-bit binary strings](results/binary-alphabet-hits.csv), coding reduced the total from 73,862 to 57,482 bytes (22.2%), but mean time rose from 0.246 to 1.277 μs. A fixed-width one-bit label would be an essential control for that case. These results are specific to the directory layout.

## Corrections required in the paper

1. **Reconcile the timing claims.** Table I on page 5 gives means of 0.76, 105 and 3.9 μs. Relative to the pointer ternary tree, the dense variant took 138.16 times as long and the plain variant 5.13 times as long. The medians imply 185.90 and 4.23 times. Neither pair supports the unqualified threefold claim in Sections IV–V. Recreate Figures 5–6 from raw data, check the dense median against Figure 5 and supply the missing binary and large-set statistics. Document how the BST was built before interpreting its unusually high times.
2. **Separate memory claims by configuration.** Table I gives factors of 12 and 9.4. The later 15 figure is a preliminary small-set observation on another platform. It cannot establish an improvement with dictionary size. Report actual retained bytes and define the denominator, padding, index tables, string ownership and allocator accounting. Distinguish the operating system, pointer size and rank width. Changing just the directory width here changed each packed tree by at most four bytes on the two word samples.
3. **Define membership and the tree.** Figure 2 and Section III need a way to keep labels on real leaves and distinguish a key from a proper prefix. For example, the sets containing only `tee` and containing both `te` and `tee` can have identical labels and links. The simulator stores one terminal bit per real node and represents every missing child with zero. With N real nodes there are 3N+1 slots, N ones and 2N+1 null slots. Corollary 4 counts null slots under this convention. It cannot give the real leaf count.
4. **Fix ranks and indexing.** For zero-based slots and inclusive rank, Theorem 1 holds. At a real slot p the zero-based node index is j = rank1(p) − 1. Earlier real nodes each contributed three child slots after the root, so child c lies at 1 + 3j + c for c in {0,1,2}. This gives Theorem 2's expression with k = j+1. Use label A[j], and round up partial blocks. Section III reverses the directions for select. A rank below the target requires moving right. Search for the first position reaching the target to handle runs of zeros.
5. **Correct dense decoding.** Let D mark code starts and the end sentinel, with zero-based select. Decode the half-open interval [select1(D,j), select1(D,j+1)). Including the next start consumes a bit of the following label. The [dense coding reference, §4.1](https://cs.uef.fi/pub/Theses/2007_MSc_Nikitin_Fedor.pdf#page=47) describes the underlying code. With logarithmic select and h visited nodes, lookup takes O(h log(H+1)) in this variant versus O(h) for byte labels. Fix the obsolete references to axioms in Corollary 3.
6. **Narrow the novelty claim.** [Benoit et al., p. 8 of the PDF](https://www.imsc.res.in/~vraman/pub/algorithmica_05.pdf#page=8) already describe a bitmap per child slot in level order. Compare with the [classic ternary search tree](https://sedgewick.io/wp-content/themes/sedgewick/papers/1998TSTsDobbs.pdf) and [practical compressed dictionaries](https://www.sciencedirect.com/science/article/pii/S0306437915001672). Linear space alone does not prove a succinct bound. Specify a lower bound and redundancy or use the term *compact*. Reference [15] describes [suffix trees](https://cs.brown.edu/courses/csci1820/spring-2022/resources/Ukkonen_1995.pdf), whereas the accompanying text discusses compressed suffix arrays.

## Publication path

A defensible revision would ask **when does label coding reduce the total cost of a static ternary dictionary?** Include the break-even analysis, fixed-width packed labels, a sorted string pool with offsets and a modern compressed dictionary as controls. Vary alphabet skew, prefix sharing and sample seeds independently. Report hit and miss workloads, build cost, peak memory and variation across runs. Release the code and data recipes. Only retain a cross-platform claim after testing the platforms directly.

A [public abstract listing under Dmitriy Kuptsov](https://publications.waset.org/abstracts/mathematical-and-computational-sciences?page=16) matches the manuscript under the title *Experimental Evaluation of Succinct Ternary Tree*. I could verify the abstract listing only. Confirm the scope of the earlier release, disclose the overlap and check the target venue's prior-publication policy before submission.

## Reproducibility and scope

The reviewed PDF has SHA-256 `72d1b15c2a52d41e67a09aaf2613fcc06153d229dd92476911f34e7024189cb3`. The original source, dictionaries, machine configuration and traces were unavailable. The new implementation uses median-first insertion, byte labels, explicit word endings, binary search over sampled ranks for select, and 32- or 64-bit directory entries on a single 64-bit host. It cannot authenticate the original measurements.

The run used an Apple M1 with 8 GiB, macOS 27.0.1 arm64, Apple Clang 21.0.0 and `-O3 -g -std=c11`. The local `/usr/share/dict/web2` file had SHA-256 `be41ad97963bf8dabedd5871d5d691596175269d540956b0f9965a885c2bbab9`. The [README](README.md) documents the commands, memory accounting and input rules. All variants were checked against binary search on the sorted keys before timing. The [summary](results/summary.csv) also includes generated workloads, alternate counter widths and negative queries.
