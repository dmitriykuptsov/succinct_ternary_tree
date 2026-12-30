# Static dictionary simulator in C

The [PDF benchmark report](benchmark-report.pdf) compares search time and retained memory on 235,976 words and one million generated keys. This repository also contains the [six-page manuscript](succinct.pdf), a [publication review](REVIEW.md) and the [measurements](results/summary.csv). The C11 implementation is an independent reconstruction. The original C source and input dictionaries were unavailable.

## Build and run

Use a C11 compiler, make, and a POSIX environment with `getline` and `clock_gettime`. The simulator has no third-party dependencies.

```sh
make
./simulator
./simulator --size 131072 --seed 42 --rounds 100 --word-bits 64
make test
make test-large
make sanitize
```

The default run generates 16,384 unique lowercase keys, verifies the answers, and times five passes. Alongside the unit and CLI tests, `make test` searches 131,072 keys in every tree. `make test-large` verifies and times a single pass over one million keys per tree. The sanitizer target uses separate AddressSanitizer and UndefinedBehaviorSanitizer binaries under `build/`.

For a small example using the paper's keys and two extra prefix queries, run the following from the repository root.

```sh
mkdir -p build
printf '%s\n' shock stock tree tee way > build/words.txt
printf '%s\n' shock stock tree tee way te trees > build/queries.txt
./simulator --dict build/words.txt --lookup tee
./simulator --dict build/words.txt --lookup te
./simulator --dict build/words.txt --queries build/queries.txt --rounds 10
./simulator --dict build/words.txt --word-bits 32 --csv > build/example.csv
```

All four variants should find `tee`, reject `te`, and report five hits in seven queries. Timing tiny sets is useful only as a smoke test.

| Option | Meaning |
|---|---|
| `--dict FILE` | Read one key per line. Strip line endings, discard blank lines and duplicates, preserve case and other whitespace. |
| `--size N` | Sample exactly N distinct keys without replacement from a file, or generate N keys of length 6–12. The default with a file uses every distinct key. |
| `--queries FILE` | Retain duplicates and empty queries. Omitting the option searches each selected key once per round. |
| `--lookup WORD` | Show each tree's membership answer and exit. |
| `--seed N` | Use the given unsigned seed for deterministic sampling and shuffling. Default 42. |
| `--rounds N` | Number of timed passes. Default 5. |
| `--word-bits 32` or `--word-bits 64` | Choose the rank superblock length and counter width. Pointers retain the host ABI. Default 64. |
| `--csv` | Emit raw elapsed nanoseconds per pass and a byte breakdown to standard output. |
| `--help` | Show the available options. |

Keys are nonempty byte strings compared in unsigned byte order. Embedded NUL bytes are rejected. UTF-8 input is matched byte for byte without case folding or normalization.

## How the simulator works

The [tree API](src/trees.h) accepts sorted, distinct keys and builds independent read-only dictionaries. The command line handles sorting and deduplication.

| Output name | Representation |
|---|---|
| `binary` | Median-split balanced binary search tree with a private string pool. |
| `ternary` | Median-first ternary search tree with three native child pointers, a byte and a word-ending flag per node. |
| `succinct` | Breadth-first ternary tree with a packed child bitmap, rank directory, terminal bitmap and one byte per label. |
| `dense` | Same topology and terminals, with frequency-ranked variable-length label codes, an alphabet table and an indexed delimiter bitmap. |

Both packed trees are built from the same pointer tree. A real node at bit position `p` has zero-based label number `j = rank1(p) - 1` using inclusive rank. Its left, middle and right child slots are `1 + 3*j + c` for `c = 0, 1, 2`. A zero slot indicates a missing child. Matching a character advances the query. Matching the last character succeeds only at a marked word ending.

The [rank directory](src/rank.c) stores cumulative counts before each word and relative counts before each byte. Select binary-searches the word counts and finishes within a word. Dense labels use the [simple dense code of Fredriksson and Nikitin](https://cs.uef.fi/pub/Theses/2007_MSc_Nikitin_Fedor.pdf#page=47). A sentinel marks the end of the last label.

## Reproduce the evaluation

The provided word-list runs use macOS `/usr/share/dict/web2`. The file is external and its checksum appears in the [review](REVIEW.md). A different list changes the experiment. Use a fresh output directory for each run.

```sh
make
sh scripts/evaluate.sh build/evaluation /usr/share/dict/web2
sh scripts/large.sh build/evaluation /usr/share/dict/web2
LC_ALL=C awk -f scripts/summary.awk build/evaluation/*.csv > build/summary.csv
```

The first script covers the two paper sizes and the binary-alphabet controls. It defaults to 100 passes and accepts `ROUNDS=2` for a short check. The second script runs the full dictionary for 100 hit-only passes, 20 mixed passes with one absent extension per key and 20 passes on one million generated keys. Pass `-` in place of the dictionary path to either script to run its generated cases alone.

To regenerate the summary from the saved raw data and rebuild the PDF, run

```sh
LC_ALL=C awk -f scripts/summary.awk results/words-*.csv results/generated-*.csv results/binary-*.csv > results/summary.csv
make report
```

The PDF target uses pdfLaTeX with the packages in [report/benchmark.tex](report/benchmark.tex). Its charts and timing tables use the saved summary. The discussion and byte breakdown describe this specific run.

Before timing, the simulator checks every requested answer against C library `bsearch`. It shuffles a shared query order each round, rotates the first variant, and checks each timed hit count. Only the batch of lookups and hit accumulation is timed. The reported mean, median and nearest-rank p95 describe the **round averages** in microseconds per query. For the CSV, divide `elapsed_ns` by `1000 * queries` for each round.

Storage counts the requested bytes retained by each independent dictionary, including structure padding, pointers, owned keys, labels and auxiliary arrays. It excludes construction scratch space, query storage and allocator overhead. `TST/bytes` is the regular ternary tree's retained bytes divided by the variant's bytes. Larger values indicate less storage.
