#ifndef ALGOS_H
#define ALGOS_H
#include <stddef.h>
#include <stdint.h>

#define UNSEEN UINT32_MAX
#define INF64 UINT64_MAX

/* Directed graph in CSR form: edges of v are adj[off[v] .. off[v+1]). */
typedef struct { uint32_t n, m; uint32_t *off, *adj, *w; } Graph;
typedef struct { uint32_t u, v, w; } Edge;
typedef struct { uint64_t d; uint32_t v; } HeapItem;

/* ---- graph.c: RNG, generators, helpers ---- */
void *xmalloc(size_t bytes);
uint64_t rng(uint64_t *state);
Edge *gen_uniform(uint32_t n, uint32_t m, uint32_t maxw, uint64_t seed);
Edge *gen_rmat(uint32_t log2n, uint32_t m, uint32_t maxw, uint64_t seed); /* skewed degrees */
Graph csr_build(uint32_t n, uint32_t m, const Edge *e);
void csr_free(Graph *g);

/* ---- algos.c ---- */
/* Kernels that also exist as hand-written bytes in hex/. Same algorithm, same
 * signature. dist/pre must be filled with UNSEEN; cur must be a copy of off. */
typedef uint64_t bfs_fn(const uint32_t *off, const uint32_t *adj, uint32_t *dist,
                        uint32_t *queue, uint32_t src);
typedef uint32_t dfs_fn(const uint32_t *off, const uint32_t *adj, uint32_t *pre,
                        uint32_t *stack, uint32_t *cur, uint32_t src);
typedef void sort_fn(uint64_t *a, size_t n);
bfs_fn bfs;       /* hop distances; returns nodes reached */
dfs_fn dfs;       /* preorder numbers; returns nodes reached */
sort_fn quicksort;

/* heap needs m+1 items; returns nodes reached */
uint32_t dijkstra(const Graph *g, uint32_t src, uint64_t *dist, HeapItem *heap);
/* Sorts e by weight in place; returns forest weight, *used = edges chosen. */
uint64_t kruskal(uint32_t n, uint32_t m, Edge *e, uint32_t *used);
uint32_t tarjan_scc(const Graph *g, uint32_t *comp);
void pagerank(const Graph *g, int iters, double damping, double *rank);

typedef struct {
    uint32_t n, m; /* m counts arcs including reverse arcs; arc i pairs with i^1 */
    uint32_t *head, *next, *to;
    uint64_t *cap;
} Flow;
Flow flow_new(uint32_t n, uint32_t max_edges);
void flow_add(Flow *f, uint32_t u, uint32_t v, uint64_t cap);
void flow_free(Flow *f);
uint64_t dinic(Flow *f, uint32_t s, uint32_t t);

/* ---- native.c: maps raw machine code (output of `zero pack`) as executable ---- */
void *load_code(const char *path);
#endif
