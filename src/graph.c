#include "algos.h"
#include <stdio.h>
#include <stdlib.h>

void *xmalloc(size_t bytes) {
    void *p = malloc(bytes ? bytes : 1);
    if (!p) { perror("malloc"); exit(1); }
    return p;
}

/* splitmix64 */
uint64_t rng(uint64_t *s) {
    uint64_t z = (*s += 0x9e3779b97f4a7c15u);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
    return z ^ (z >> 31);
}

Edge *gen_uniform(uint32_t n, uint32_t m, uint32_t maxw, uint64_t seed) {
    Edge *e = xmalloc(m * sizeof *e);
    for (uint32_t i = 0; i < m; i++) {
        e[i].u = rng(&seed) % n;
        e[i].v = rng(&seed) % n;
        e[i].w = 1 + rng(&seed) % maxw;
    }
    return e;
}

Edge *gen_rmat(uint32_t log2n, uint32_t m, uint32_t maxw, uint64_t seed) {
    Edge *e = xmalloc(m * sizeof *e);
    for (uint32_t i = 0; i < m; i++) {
        uint32_t u = 0, v = 0;
        for (uint32_t b = 0; b < log2n; b++) {
            uint32_t r = rng(&seed) % 100; /* a=57 b=19 c=19 d=5, as in Graph500 */
            u = u << 1 | (r >= 76);
            v = v << 1 | ((r >= 57 && r < 76) || r >= 95);
        }
        e[i] = (Edge){u, v, 1 + rng(&seed) % maxw};
    }
    return e;
}

Graph csr_build(uint32_t n, uint32_t m, const Edge *e) {
    Graph g = {n, m, calloc((size_t)n + 2, 4), xmalloc(m * 4ul), xmalloc(m * 4ul)};
    if (!g.off) { perror("calloc"); exit(1); }
    /* Counting sort shifted by one, so off[] ends up correct without a copy. */
    for (uint32_t i = 0; i < m; i++) g.off[e[i].u + 2]++;
    for (uint32_t v = 2; v <= n; v++) g.off[v] += g.off[v - 1];
    for (uint32_t i = 0; i < m; i++) {
        uint32_t p = g.off[e[i].u + 1]++;
        g.adj[p] = e[i].v;
        g.w[p] = e[i].w;
    }
    return g;
}

void csr_free(Graph *g) { free(g->off); free(g->adj); free(g->w); }
