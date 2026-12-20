/* Every result is checked against an independent oracle (a simpler algorithm)
 * on small inputs, and against a certificate (a property that proves the answer)
 * on large ones. Usage: test <bindir> <group> */
#include "../src/algos.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static uint64_t checks;
#define CHECK(c) do { checks++; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)

static bfs_fn *bfs_impl[2] = {bfs};
static dfs_fn *dfs_impl[2] = {dfs};
static sort_fn *sort_impl[3] = {quicksort};

/* Buffer between two PROT_NONE pages, flush against the upper one (or the lower
 * one). Catches out-of-bounds access by the raw bytes, which ASan cannot see. */
typedef struct { char *map; size_t len; void *p; } Guard;
static Guard guard(size_t bytes, int low) {
    size_t body = (bytes + 4095) / 4096 * 4096;
    Guard g = {.len = body + 8192};
    g.map = mmap(NULL, g.len, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(g.map != MAP_FAILED);
    if (body) CHECK(!mprotect(g.map + 4096, body, PROT_READ | PROT_WRITE));
    g.p = low ? g.map + 4096 : g.map + 4096 + body - bytes;
    return g;
}
static void unguard(Guard g) { munmap(g.map, g.len); }

/* ---- sorting ---- */
static int u64_cmp(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
static void check_sort(const uint64_t *in, size_t n) {
    uint64_t *want = xmalloc(n * 8);
    if (n) memcpy(want, in, n * 8);
    qsort(want, n, 8, u64_cmp);
    for (int k = 0; k < 3; k++)
        for (int low = 0; low < 2; low++) {
            Guard g = guard(n * 8, low);
            if (n) memcpy(g.p, in, n * 8);
            sort_impl[k](g.p, n);
            CHECK(!n || !memcmp(g.p, want, n * 8));
            unguard(g);
        }
    free(want);
}
static void test_sort(void) {
    uint64_t s = 1, a[8] = {0};
    /* every array of length 0..6 over {0..3}, plus extreme values */
    for (size_t n = 0; n <= 6; n++)
        for (uint32_t code = 0; code < 1u << (2 * n); code++) {
            for (size_t i = 0; i < n; i++) a[i] = (code >> (2 * i) & 3) * 0x5555555555555555u;
            check_sort(a, n);
        }
    size_t sizes[] = {7, 8, 31, 100, 1000, 4096, 65537, 1000000, 5000000};
    for (size_t z = 0; z < sizeof sizes / sizeof *sizes; z++) {
        size_t n = sizes[z];
        uint64_t *v = xmalloc(n * 8);
        for (int shape = 0; shape < 9; shape++) {
            for (size_t i = 0; i < n; i++) switch (shape) {
                case 0: v[i] = rng(&s); break;
                case 1: v[i] = i; break;
                case 2: v[i] = n - i; break;
                case 3: v[i] = 42; break;
                case 4: v[i] = rng(&s) & 1; break;
                case 5: v[i] = rng(&s) % 100; break;
                case 6: v[i] = i % 1024; break;                   /* sawtooth */
                case 7: v[i] = i < n / 2 ? i : n - i; break;      /* organ pipe: kills a middle pivot */
                case 8: v[i] = rng(&s) % 100 ? i : rng(&s); break; /* nearly sorted */
            }
            check_sort(v, n);
        }
        free(v);
    }
}

/* ---- random graphs of assorted shapes ---- */
static Graph small_graph(uint64_t *s, uint32_t maxn) {
    uint32_t n = 1 + rng(s) % maxn, m = rng(s) % (4 * n + 1);
    Edge *e = gen_uniform(n, m, rng(s) % 2 ? 3 : 1000, rng(s));
    Graph g = csr_build(n, m, e);
    free(e);
    return g;
}
enum { SHAPES = 7 };
static Graph large_graph(int shape) {
    uint32_t n = 1 << 18, m = 1 << 21;
    Edge *e;
    switch (shape) {
    case 0: e = gen_uniform(n, m, 1000, 7); break;
    case 1: e = gen_rmat(18, m, 1000, 7); break;
    case 2: m = n; e = gen_uniform(n, m, 1000, 8); break; /* barely connected */
    case 3: m = n - 1; e = xmalloc(m * sizeof *e);        /* path: max DFS depth */
        for (uint32_t i = 0; i < m; i++) e[i] = (Edge){i, i + 1, i % 9 + 1};
        break;
    case 4: m = n - 1; e = xmalloc(m * sizeof *e);        /* star: max degree */
        for (uint32_t i = 0; i < m; i++) e[i] = (Edge){0, i + 1, i % 9 + 1};
        break;
    case 5: m = n; e = xmalloc(m * sizeof *e);            /* one big cycle */
        for (uint32_t i = 0; i < m; i++) e[i] = (Edge){i, (i + 1) % n, 1};
        break;
    default: {                                            /* 512x512 grid, both ways */
        m = 0; e = xmalloc(4ul * n * sizeof *e);
        uint64_t s = 3;
        for (uint32_t v = 0; v < n; v++) {
            if (v % 512 != 511) { e[m++] = (Edge){v, v + 1, 1 + rng(&s) % 50}; e[m++] = (Edge){v + 1, v, 1 + rng(&s) % 50}; }
            if (v + 512 < n) { e[m++] = (Edge){v, v + 512, 1 + rng(&s) % 50}; e[m++] = (Edge){v + 512, v, 1 + rng(&s) % 50}; }
        }
    }}
    Graph g = csr_build(n, m, e);
    free(e);
    return g;
}

/* ---- BFS / DFS ---- */
static uint32_t ref_count;
static void ref_dfs(const Graph *g, uint32_t v, uint32_t *pre) {
    pre[v] = ref_count++;
    for (uint32_t i = g->off[v]; i < g->off[v + 1]; i++)
        if (pre[g->adj[i]] == UNSEEN) ref_dfs(g, g->adj[i], pre);
}
static void check_traversal(const Graph *g, uint32_t src, int small) {
    uint32_t n = g->n;
    size_t b = n * 4ul;
    uint32_t *first_dist = NULL, *first_pre = NULL;
    for (int k = 0; k < 2; k++) {
        Guard gd = guard(b, 0), gq = guard(b, 0), gp = guard(b, 0), gs = guard(b, 0), gc = guard(b, 0);
        uint32_t *dist = gd.p, *queue = gq.p, *pre = gp.p, *cur = gc.p;
        memset(dist, 0xff, b); memset(pre, 0xff, b); memcpy(cur, g->off, b);
        uint64_t nb = bfs_impl[k](g->off, g->adj, dist, queue, src);
        uint64_t nd = dfs_impl[k](g->off, g->adj, pre, gs.p, cur, src);
        CHECK(nb == nd);

        /* Distance certificate: no edge shortens a distance, each one is achieved. */
        uint8_t *ok = calloc(n, 1), *seen = calloc(n, 1);
        uint64_t reached = 0;
        CHECK(dist[src] == 0 && pre[src] == 0 && queue[0] == src);
        ok[src] = 1;
        for (uint32_t v = 0; v < n; v++) {
            CHECK((dist[v] == UNSEEN) == (pre[v] == UNSEEN));
            if (dist[v] == UNSEEN) continue;
            reached++;
            CHECK(pre[v] < nd && !seen[pre[v]]);
            seen[pre[v]] = 1;
            CHECK(cur[v] == g->off[v + 1]);
            for (uint32_t i = g->off[v]; i < g->off[v + 1]; i++) {
                uint32_t u = g->adj[i];
                CHECK(dist[u] != UNSEEN && dist[u] <= dist[v] + 1);
                if (dist[u] == dist[v] + 1) ok[u] = 1;
            }
        }
        CHECK(reached == nb);
        for (uint32_t v = 0; v < n; v++) CHECK(dist[v] == UNSEEN || ok[v]);
        for (uint64_t i = 1; i < nb; i++) CHECK(dist[queue[i - 1]] <= dist[queue[i]]);
        free(ok); free(seen);

        if (small) {
            uint32_t *ref = xmalloc(b);
            memset(ref, 0xff, b);
            ref_count = 0;
            ref_dfs(g, src, ref);
            CHECK(!memcmp(ref, pre, b));
            free(ref);
        }
        if (!k) {
            first_dist = xmalloc(b); memcpy(first_dist, dist, b);
            first_pre = xmalloc(b); memcpy(first_pre, pre, b);
        } else CHECK(!memcmp(first_dist, dist, b) && !memcmp(first_pre, pre, b));
        unguard(gd); unguard(gq); unguard(gp); unguard(gs); unguard(gc);
    }
    free(first_dist); free(first_pre);
}
static void test_traversal(void) {
    uint64_t s = 2;
    for (int i = 0; i < 5000; i++) {
        Graph g = small_graph(&s, 60);
        check_traversal(&g, rng(&s) % g.n, 1);
        csr_free(&g);
    }
    for (int shape = 0; shape < SHAPES; shape++) {
        Graph g = large_graph(shape);
        for (int i = 0; i < 3; i++) check_traversal(&g, i ? rng(&s) % g.n : 0, 0);
        csr_free(&g);
    }
}

/* ---- Dijkstra ---- */
static void check_dijkstra(const Graph *g, uint32_t src, int small) {
    uint64_t *d = xmalloc(g->n * 8ul);
    HeapItem *heap = xmalloc((g->m + 1ul) * sizeof *heap);
    uint32_t got = dijkstra(g, src, d, heap), reached = 0;
    uint8_t *ok = calloc(g->n, 1);
    CHECK(d[src] == 0);
    ok[src] = 1;
    for (uint32_t v = 0; v < g->n; v++) {
        if (d[v] == INF64) continue;
        reached++;
        for (uint32_t i = g->off[v]; i < g->off[v + 1]; i++) {
            CHECK(d[g->adj[i]] <= d[v] + g->w[i]);
            if (d[g->adj[i]] == d[v] + g->w[i]) ok[g->adj[i]] = 1;
        }
    }
    CHECK(got == reached);
    for (uint32_t v = 0; v < g->n; v++) CHECK(d[v] == INF64 || ok[v]); /* weights >= 1 */
    if (small) { /* Bellman-Ford */
        uint64_t *r = xmalloc(g->n * 8ul);
        for (uint32_t v = 0; v < g->n; v++) r[v] = INF64;
        r[src] = 0;
        for (uint32_t it = 0; it < g->n; it++)
            for (uint32_t v = 0; v < g->n; v++)
                for (uint32_t i = g->off[v]; r[v] != INF64 && i < g->off[v + 1]; i++)
                    if (r[v] + g->w[i] < r[g->adj[i]]) r[g->adj[i]] = r[v] + g->w[i];
        CHECK(!memcmp(r, d, g->n * 8ul));
        free(r);
    }
    free(d); free(heap); free(ok);
}
static void test_dijkstra(void) {
    uint64_t s = 3;
    for (int i = 0; i < 5000; i++) {
        Graph g = small_graph(&s, 60);
        check_dijkstra(&g, rng(&s) % g.n, 1);
        csr_free(&g);
    }
    for (int shape = 0; shape < SHAPES; shape++) {
        Graph g = large_graph(shape);
        for (int i = 0; i < 3; i++) check_dijkstra(&g, i ? rng(&s) % g.n : 0, 0);
        csr_free(&g);
    }
}

/* ---- MST against O(n^2) Prim ---- */
static void test_mst(void) {
    uint64_t s = 4;
    for (int it = 0; it < 3000; it++) {
        uint32_t n = 1 + rng(&s) % 60, m = rng(&s) % (4 * n + 1), used, want_used = 0;
        if (it < 5) { n = 2000; m = 100000; }
        Edge *e = gen_uniform(n, m, it % 2 ? 5 : 100000, rng(&s));
        uint32_t *w = xmalloc((size_t)n * n * 4), *best = xmalloc(n * 4ul);
        uint8_t *in = calloc(n, 1);
        uint64_t want = 0;
        memset(w, 0xff, (size_t)n * n * 4);
        memset(best, 0xff, n * 4ul);
        for (uint32_t i = 0; i < m; i++) {
            size_t a = (size_t)e[i].u * n + e[i].v, b = (size_t)e[i].v * n + e[i].u;
            if (e[i].w < w[a]) w[a] = w[b] = e[i].w;
        }
        for (uint32_t step = 0; step < n; step++) {
            uint32_t v = UNSEEN;
            for (uint32_t u = 0; u < n; u++) if (!in[u] && (v == UNSEEN || best[u] < best[v])) v = u;
            in[v] = 1;
            if (best[v] != UNSEEN) { want += best[v]; want_used++; }
            for (uint32_t u = 0; u < n; u++) if (w[(size_t)v * n + u] < best[u]) best[u] = w[(size_t)v * n + u];
        }
        CHECK(kruskal(n, m, e, &used) == want);
        CHECK(used == want_used);
        free(e); free(w); free(best); free(in);
    }
}

/* ---- SCC against transitive closure ---- */
static void test_scc(void) {
    uint64_t s = 5;
    for (int it = 0; it < 5000; it++) {
        Graph g = small_graph(&s, 60);
        uint64_t r[60] = {0}; /* r[v] = bitset reachable from v */
        for (uint32_t v = 0; v < g.n; v++) {
            r[v] = 1ull << v;
            for (uint32_t i = g.off[v]; i < g.off[v + 1]; i++) r[v] |= 1ull << g.adj[i];
        }
        for (uint32_t k = 0; k < g.n; k++)
            for (uint32_t v = 0; v < g.n; v++) if (r[v] >> k & 1) r[v] |= r[k];
        uint32_t comp[60], comps = tarjan_scc(&g, comp), roots = 0;
        for (uint32_t v = 0; v < g.n; v++) {
            int root = 1;
            for (uint32_t u = 0; u < g.n; u++) {
                int same = (r[v] >> u & 1) && (r[u] >> v & 1);
                CHECK((comp[v] == comp[u]) == same);
                if (same && u < v) root = 0;
            }
            roots += root;
        }
        CHECK(comps == roots);
        csr_free(&g);
    }
    for (int shape = 0; shape < SHAPES; shape++) {
        Graph g = large_graph(shape);
        uint32_t *comp = xmalloc(g.n * 4ul), c = tarjan_scc(&g, comp);
        /* Tarjan numbers components in reverse topological order. */
        for (uint32_t v = 0; v < g.n; v++)
            for (uint32_t i = g.off[v]; i < g.off[v + 1]; i++) CHECK(comp[g.adj[i]] <= comp[v]);
        if (shape == 3 || shape == 4) CHECK(c == g.n);
        if (shape == 5 || shape == 6) CHECK(c == 1);
        free(comp);
        csr_free(&g);
    }
}

/* ---- PageRank against a dense matrix ---- */
static void test_pagerank(void) {
    uint64_t s = 6;
    for (int it = 0; it < 1000; it++) {
        Graph g = small_graph(&s, 40);
        uint32_t n = g.n;
        double M[40][40] = {{0}}, x[40], y[40], got[40];
        for (uint32_t v = 0; v < n; v++) {
            uint32_t deg = g.off[v + 1] - g.off[v];
            for (uint32_t u = 0; u < n && !deg; u++) M[u][v] = 1.0 / n;
            for (uint32_t i = g.off[v]; i < g.off[v + 1]; i++) M[g.adj[i]][v] += 1.0 / deg;
            x[v] = 1.0 / n;
        }
        for (int k = 0; k < 30; k++) {
            for (uint32_t u = 0; u < n; u++) {
                y[u] = 0.15 / n;
                for (uint32_t v = 0; v < n; v++) y[u] += 0.85 * M[u][v] * x[v];
            }
            memcpy(x, y, sizeof x);
        }
        pagerank(&g, 30, 0.85, got);
        for (uint32_t v = 0; v < n; v++) CHECK(fabs(got[v] - x[v]) < 1e-12);
        csr_free(&g);
    }
    for (int shape = 0; shape < SHAPES; shape++) {
        Graph g = large_graph(shape);
        double *r = xmalloc(g.n * sizeof *r), sum = 0;
        pagerank(&g, 20, 0.85, r);
        for (uint32_t v = 0; v < g.n; v++) { CHECK(r[v] > 0); sum += r[v]; }
        CHECK(fabs(sum - 1) < 1e-9);
        free(r);
        csr_free(&g);
    }
}

/* ---- max flow: conservation + min cut certificate, plus Edmonds-Karp ---- */
static void check_flow(uint32_t n, uint32_t m, const Edge *e, uint32_t s, uint32_t t, int small) {
    Flow f = flow_new(n, m);
    for (uint32_t i = 0; i < m; i++) flow_add(&f, e[i].u, e[i].v, e[i].w);
    uint64_t got = dinic(&f, s, t), cut = 0;
    int64_t *net = calloc(n, sizeof *net);
    uint8_t *side = calloc(n, 1);
    uint32_t *q = xmalloc(n * 4ul), head = 0, tail = 1;
    q[0] = s; side[s] = 1;
    while (head < tail)
        for (uint32_t a = f.head[q[head++]]; a != UNSEEN; a = f.next[a])
            if (f.cap[a] && !side[f.to[a]]) { side[f.to[a]] = 1; q[tail++] = f.to[a]; }
    CHECK(!side[t]);
    for (uint32_t i = 0; i < m; i++) {
        uint64_t flow = f.cap[2 * i + 1];
        CHECK(flow <= e[i].w && f.cap[2 * i] + flow == e[i].w);
        net[e[i].u] -= flow; net[e[i].v] += flow;
        if (side[e[i].u] && !side[e[i].v]) cut += e[i].w;
    }
    for (uint32_t v = 0; v < n; v++)
        CHECK(net[v] == (v == s ? -(int64_t)got : v == t ? (int64_t)got : 0));
    CHECK(cut == got);
    if (small) {
        uint64_t c[40][40] = {{0}}, want = 0;
        for (uint32_t i = 0; i < m; i++) c[e[i].u][e[i].v] += e[i].w;
        for (;;) {
            int par[40];
            memset(par, -1, sizeof par);
            par[s] = s; q[0] = s; head = 0; tail = 1;
            while (head < tail) {
                uint32_t v = q[head++];
                for (uint32_t u = 0; u < n; u++) if (c[v][u] && par[u] < 0) { par[u] = v; q[tail++] = u; }
            }
            if (par[t] < 0) break;
            uint64_t push = INF64;
            for (uint32_t v = t; v != s; v = par[v]) if (c[par[v]][v] < push) push = c[par[v]][v];
            for (uint32_t v = t; v != s; v = par[v]) { c[par[v]][v] -= push; c[v][par[v]] += push; }
            want += push;
        }
        CHECK(got == want);
    }
    free(net); free(side); free(q);
    flow_free(&f);
}
static void test_flow(void) {
    uint64_t s = 7;
    for (int i = 0; i < 5000; i++) {
        uint32_t n = 2 + rng(&s) % 39, m = rng(&s) % (6 * n), a = rng(&s) % n;
        Edge *e = gen_uniform(n, m, i % 2 ? 1 : 100, rng(&s));
        check_flow(n, m, e, a, (a + 1 + rng(&s) % (n - 1)) % n, 1);
        free(e);
    }
    Edge *e = gen_uniform(50000, 1000000, 1000, 9);
    for (uint32_t i = 0; i < 2000; i++) { /* many arcs out of s and into t */
        e[i].u = 0; e[i].w = 100000;
        e[i + 2000].v = 1; e[i + 2000].w = 100000;
    }
    check_flow(50000, 1000000, e, 0, 1, 0);
    free(e);
    e = gen_rmat(15, 500000, 1000, 10);
    check_flow(1 << 15, 500000, e, 0, 1, 0);
    free(e);
}

int main(int argc, char **argv) {
    static const struct { const char *name; void (*run)(void); } groups[] = {
        {"sort", test_sort}, {"traversal", test_traversal}, {"dijkstra", test_dijkstra},
        {"mst", test_mst}, {"scc", test_scc}, {"pagerank", test_pagerank}, {"flow", test_flow}};
    if (argc != 3) { fprintf(stderr, "usage: test <bindir> <group>\n"); return 2; }
    char path[4096];
#define LOAD(slot, name) (snprintf(path, sizeof path, "%s/" name ".bin", argv[1]), slot = load_code(path))
    LOAD(bfs_impl[1], "bfs");
    LOAD(dfs_impl[1], "dfs");
    LOAD(sort_impl[1], "quicksort");
    LOAD(sort_impl[2], "heapsort");
    for (size_t i = 0; i < sizeof groups / sizeof *groups; i++)
        if (!strcmp(argv[2], groups[i].name)) {
            groups[i].run();
            printf("PASS %-10s %12lu checks\n", argv[2], checks);
            return 0;
        }
    fprintf(stderr, "unknown group %s\n", argv[2]);
    return 2;
}
