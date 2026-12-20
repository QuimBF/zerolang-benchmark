CC     = gcc
CFLAGS = -std=gnu11 -O2 -march=native -Wall -Wextra
SAN    = -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
ZERO   = zero
B      = build
SRC    = src/algos.c src/graph.c src/native.c
KERNELS = bfs dfs quicksort heapsort
BINS   = $(KERNELS:%=$B/%.bin)
GROUPS_ = sort traversal dijkstra mst scc pagerank flow

all: $B/test $B/test-san $B/bench $(BINS)

$B:
	mkdir -p $B
$B/%.bin: hex/%.hex | $B
	$(ZERO) lint --file $< > $B/$*.lint.json
	$(ZERO) pack --file $< --out $@ > /dev/null
$B/test: tests/test.c $(SRC) src/algos.h | $B
	$(CC) $(CFLAGS) tests/test.c $(SRC) -lm -o $@
$B/test-san: tests/test.c $(SRC) src/algos.h | $B
	$(CC) $(CFLAGS) $(SAN) tests/test.c $(SRC) -lm -o $@
$B/bench: bench/bench.c $(SRC) src/algos.h | $B
	$(CC) $(CFLAGS) bench/bench.c $(SRC) -o $@

# Each group runs in the optimized and in the ASan+UBSan build. Use `make -j8 test`.
test: $(GROUPS_:%=run-test-%) $(GROUPS_:%=run-test-san-%)
run-test-san-%: $B/test-san $(BINS)
	@echo "[san] $$($B/test-san $B $*)"
run-test-%: $B/test $(BINS)
	@echo "[O2]  $$($B/test $B $*)"

bench: $B/bench $(BINS)
	$B/bench $B

clean:
	rm -rf $B
.PHONY: all test bench clean
