/* Prints a Markdown table. Usage: bench <bindir> [scale]; scale 0 is the full
 * size, each step down halves the inputs. */
#include "../src/algos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { RUNS = 5 };
static double t[RUNS];
static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}
static int dcmp(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static int u64_cmp(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
static void libc_qsort(uint64_t *a, size_t n) { qsort(a, n, 8, u64_cmp); }

/* items: elements or edges processed, for throughput. sum: result digest, must
 * match between C and bytes. */
static void row(const char *algo, const char *impl, const char *input, double items, uint64_t sum) {
    qsort(t, RUNS, sizeof *t, dcmp);
    printf("| %s | %s | %s | %.1f | %.1f | %.1f | %.1f | `%016lx` |\n", algo, impl, input,
           t[RUNS / 2] * 1e3, t[0] * 1e3, t[RUNS - 1] * 1e3, items / t[RUNS / 2] / 1e6, sum);
    fflush(stdout);
}
static uint64_t digest(const void *p, size_t words32) {
    const uint32_t *w = p;
    uint64_t h = 0;
    for (size_t i = 0; i < words32; i++) h = (h ^ w[i]) * 0x100000001b3u;
    return h;
}
#define TIME(setup, body) for (int r_ = 0; r_ < RUNS; r_++) { \
    setup; double t0_ = now(); body; t[r_] = now() - t0_; }

static void *code(const char *dir, const char *name) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s.bin", dir, name);
    return load_code(path);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: bench <bindir> [scale]\n"); return 2; }
    int scale = argc > 2 ? atoi(argv[2]) : 0;
    if (scale < 0 || scale > 10) { fprintf(stderr, "scale must be 0..10\n"); return 2; }
    char in[128];
    puts("| Algorithm | Implementation | Input | Median ms | Min ms | Max ms | M items/s | Digest |\n"
         "|---|---|---|---:|---:|---:|---:|---|");

    struct { const char *algo, *impl; sort_fn *f; } sorts[] = {
        {"Quicksort", "C", quicksort}, {"Quicksort", "zerolang bytes", code(argv[1], "quicksort")},
        {"Heapsort", "zerolang catalog", code(argv[1], "heapsort")}, {"qsort()", "glibc", libc_qsort}};
    size_t n = 50000000ul >> scale;
    uint64_t *src = xmalloc(n * 8), *a = xmalloc(n * 8), s = 1;
    for (size_t i = 0; i < n; i++) src[i] = rng(&s);
    snprintf(in, sizeof in, "%zu random u64", n);
    for (int k = 0; k < 4; k++) {
        TIME(memcpy(a, src, n * 8), sorts[k].f(a, n));
        row(sorts[k].algo, sorts[k].impl, in, n, digest(a, n * 2));
    }
    free(src); free(a);

    for (int kind = 0; kind < 2; kind++) {
        uint32_t lg = 22 - scale, V = 1u << lg, m = 1u << (lg + 3);
        Edge *e = kind ? gen_rmat(lg, m, 1000, 42) : gen_uniform(V, m, 1000, 42);
        Graph g = csr_build(V, m, e);
        snprintf(in, sizeof in, "%s, %u nodes, %u edges", kind ? "R-MAT" : "uniform", V, m);
        size_t b = V * 4ul;
        uint32_t *x = xmalloc(b), *y = xmalloc(b), *z = xmalloc(b), start = 0;
        for (uint32_t v = 1; v < V; v++) /* start at the hub, so most nodes are reached */
            if (g.off[v + 1] - g.off[v] > g.off[start + 1] - g.off[start]) start = v;
        bfs_fn *bf[2] = {bfs, code(argv[1], "bfs")};
        dfs_fn *df[2] = {dfs, code(argv[1], "dfs")};
        const char *impl[2] = {"C", "zerolang bytes"};
        for (int k = 0; k < 2; k++) {
            TIME(memset(x, 0xff, b); memset(y, 0, b), bf[k](g.off, g.adj, x, y, start));
            row("BFS", impl[k], in, m, digest(x, V));
        }
        for (int k = 0; k < 2; k++) {
            TIME(memset(x, 0xff, b); memset(y, 0, b); memcpy(z, g.off, b),
                 df[k](g.off, g.adj, x, y, z, start));
            row("DFS", impl[k], in, m, digest(x, V));
        }
        uint64_t *d = xmalloc(V * 8ul);
        HeapItem *h = xmalloc((m + 1ul) * sizeof *h);
        TIME(memset(h, 0, (m + 1ul) * sizeof *h), dijkstra(&g, start, d, h));
        row("Dijkstra", "C", in, m, digest(d, V * 2ul));
        free(h);
        uint32_t comps = 0;
        TIME(, comps = tarjan_scc(&g, x));
        row("Tarjan SCC", "C", in, m, comps);
        double *pr = (double *)d;
        TIME(, pagerank(&g, 20, 0.85, pr));
        row("PageRank x20", "C", in, m * 20.0, digest(pr, V * 2ul));
        Edge *e2 = xmalloc(m * sizeof *e2);
        uint32_t used;
        uint64_t weight = 0;
        TIME(memcpy(e2, e, m * sizeof *e2), weight = kruskal(V, m, e2, &used));
        row("Kruskal MST", "C", in, m, weight);
        free(e2); free(d); free(x); free(y); free(z); free(e);
        csr_free(&g);
    }

    uint32_t V = 400000u >> scale, m = 4000000u >> scale, taps = 4000u >> scale;
    Edge *e = gen_uniform(V, m, 1000, 43);
    for (uint32_t i = 0; i < taps; i++) { /* wide source and sink, or the cut is trivial */
        e[i].u = 0; e[i].w = 100000;
        e[i + taps].v = 1; e[i + taps].w = 100000;
    }
    Flow f = {0};
    uint64_t flow = 0;
    TIME(if (r_) flow_free(&f); f = flow_new(V, m);
         for (uint32_t i = 0; i < m; i++) flow_add(&f, e[i].u, e[i].v, e[i].w),
         flow = dinic(&f, 0, 1));
    snprintf(in, sizeof in, "uniform, %u nodes, %u edges", V, m);
    row("Dinic max flow", "C", in, m, flow);
    flow_free(&f); free(e);
    return 0;
}
