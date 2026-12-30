CC ?= cc
CFLAGS ?= -O3 -g
WARN = -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
LIB = src/trees.c src/rank.c
HEADERS = src/trees.h src/rank.h

.PHONY: all test test-large sanitize report clean
all: simulator

simulator: src/simulator.c $(LIB) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/simulator.c $(LIB) $(LDFLAGS) -o $@

test_trees: tests/test_trees.c $(LIB) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc tests/test_trees.c $(LIB) $(LDFLAGS) -o $@

test: test_trees simulator
	./test_trees
	sh tests/cli.sh ./simulator
	./simulator --size 131072 --rounds 1 --seed 42

test-large: simulator
	./simulator --size 1000000 --rounds 1 --seed 42

report: benchmark-report.pdf

benchmark-report.pdf: report/benchmark.tex results/summary.csv
	mkdir -p build
	pdflatex -halt-on-error -interaction=nonstopmode -output-directory=build report/benchmark.tex
	cp build/benchmark.pdf $@

SAN_FLAGS = -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
sanitize:
	mkdir -p build
	$(CC) $(CPPFLAGS) $(SAN_FLAGS) $(WARN) -Isrc tests/test_trees.c $(LIB) $(LDFLAGS) -o build/test_san
	$(CC) $(CPPFLAGS) $(SAN_FLAGS) $(WARN) -Isrc src/simulator.c $(LIB) $(LDFLAGS) -o build/simulator_san
	./build/test_san
	sh tests/cli.sh ./build/simulator_san

clean:
	$(RM) simulator test_trees
