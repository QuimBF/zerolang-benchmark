#include "algos.h"
#include <stdlib.h>
#include <string.h>

uint64_t bfs(const uint32_t *off, const uint32_t *adj, uint32_t *dist,
             uint32_t *queue, uint32_t src) {
    uint64_t head = 0, tail = 1;
    dist[src] = 0;
    queue[0] = src;
    while (head < tail) {
        uint32_t v = queue[head++], d = dist[v] + 1;
        for (uint64_t i = off[v], end = off[v + 1]; i < end; i++) {
            uint32_t u = adj[i];
            if (dist[u] == UNSEEN) {
                dist[u] = d;
                queue[tail++] = u;
            }
        }
    }
    return tail;
}

uint32_t dfs(const uint32_t *off, const uint32_t *adj, uint32_t *pre,
             uint32_t *stack, uint32_t *cur, uint32_t src) {
    uint64_t sp = 1;
    uint32_t count = 1;
    pre[src] = 0;
    stack[0] = src;
    while (sp) {
        uint32_t v = stack[sp - 1], i = cur[v];
        if (i >= off[v + 1]) { sp--; continue; }
        cur[v]++;
        uint32_t u = adj[i];
        if (pre[u] == UNSEEN) {
            pre[u] = count++;
            stack[sp++] = u;
        }
    }
    return count;
}

/* Hoare partition with a pseudo-random pivot: a middle pivot is O(n^2) on
 * organ-pipe input. The pivot is never *hi, which would not terminate. Recurses
 * into the smaller half only, so the stack stays O(log n). No insertion-sort
 * cutoff: keeps it equal to the bytes. The seed is threaded through the calls.
 * ponytail: the index product needs n <= 2^32; use a 128-bit product beyond. */
static uint32_t qs(uint64_t *lo, uint64_t *hi, uint32_t seed) {
    while (lo < hi) {
        seed *= 0x915f77f5u;
        uint64_t pivot = lo[(uint64_t)(hi - lo) * seed >> 32], *i = lo - 1, *j = hi + 1;
        for (;;) {
            do i++; while (*i < pivot);
            do j--; while (*j > pivot);
            if (i >= j) break;
            uint64_t t = *i; *i = *j; *j = t;
        }
        if (j - lo <= hi - (j + 1)) { seed = qs(lo, j, seed); lo = j + 1; }
        else { seed = qs(j + 1, hi, seed); hi = j; }
    }
    return seed;
}
void quicksort(uint64_t *a, size_t n) { if (n > 1) qs(a, a + n - 1, 1); }

/* Binary heap with lazy deletion. */
uint32_t dijkstra(const Graph *g, uint32_t src, uint64_t *dist, HeapItem *h) {
    uint32_t reached = 0;
    size_t size = 1;
    for (uint32_t v = 0; v < g->n; v++) dist[v] = INF64;
    dist[src] = 0;
    h[0] = (HeapItem){0, src};
    while (size) {
        HeapItem top = h[0], last = h[--size];
        size_t i = 0;
        for (size_t c; (c = 2 * i + 1) < size; i = c) {
            if (c + 1 < size && h[c + 1].d < h[c].d) c++;
            if (last.d <= h[c].d) break;
            h[i] = h[c];
        }
        h[i] = last;
        if (top.d != dist[top.v]) continue; /* stale entry */
        reached++;
        for (uint32_t e = g->off[top.v]; e < g->off[top.v + 1]; e++) {
            uint32_t u = g->adj[e];
            uint64_t d = top.d + g->w[e];
            if (d >= dist[u]) continue;
            dist[u] = d;
            size_t k = size++;
            for (; k && h[(k - 1) / 2].d > d; k = (k - 1) / 2) h[k] = h[(k - 1) / 2];
            h[k] = (HeapItem){d, u};
        }
    }
    return reached;
}

static int edge_cmp(const void *a, const void *b) {
    uint32_t x = ((const Edge *)a)->w, y = ((const Edge *)b)->w;
    return (x > y) - (x < y);
}
uint64_t kruskal(uint32_t n, uint32_t m, Edge *e, uint32_t *used) {
    uint32_t *p = xmalloc(n * 4ul), *size = xmalloc(n * 4ul);
    uint64_t total = 0;
    *used = 0;
    for (uint32_t v = 0; v < n; v++) { p[v] = v; size[v] = 1; }
    qsort(e, m, sizeof *e, edge_cmp);
    for (uint32_t i = 0; i < m && *used + 1 < n; i++) {
        uint32_t a = e[i].u, b = e[i].v;
        while (p[a] != a) a = p[a] = p[p[a]];
        while (p[b] != b) b = p[b] = p[p[b]];
        if (a == b) continue;
        if (size[a] < size[b]) { uint32_t t = a; a = b; b = t; }
        p[b] = a;
        size[a] += size[b];
        total += e[i].w;
        ++*used;
    }
    free(p); free(size);
    return total;
}

/* Iterative Tarjan: a recursive one overflows the stack on large graphs. */
uint32_t tarjan_scc(const Graph *g, uint32_t *comp) {
    size_t bytes = g->n * 4ul;
    uint32_t *idx = xmalloc(bytes), *low = xmalloc(bytes), *cur = xmalloc(bytes);
    uint32_t *call = xmalloc(bytes), *st = xmalloc(bytes);
    uint32_t time = 0, comps = 0, sp = 0, cp = 0;
    memset(idx, 0xff, bytes);
    memset(comp, 0xff, bytes);
    memcpy(cur, g->off, bytes);
    for (uint32_t r = 0; r < g->n; r++) {
        if (idx[r] != UNSEEN) continue;
        idx[r] = low[r] = time++;
        call[cp++] = st[sp++] = r;
        while (cp) {
            uint32_t v = call[cp - 1];
            if (cur[v] < g->off[v + 1]) {
                uint32_t u = g->adj[cur[v]++];
                if (idx[u] == UNSEEN) {
                    idx[u] = low[u] = time++;
                    call[cp++] = st[sp++] = u;
                } else if (comp[u] == UNSEEN && idx[u] < low[v]) low[v] = idx[u];
                continue;
            }
            cp--;
            if (cp && low[v] < low[call[cp - 1]]) low[call[cp - 1]] = low[v];
            if (low[v] == idx[v]) {
                uint32_t u;
                do comp[u = st[--sp]] = comps; while (u != v);
                comps++;
            }
        }
    }
    free(idx); free(low); free(cur); free(call); free(st);
    return comps;
}

void pagerank(const Graph *g, int iters, double damping, double *rank) {
    double *next = xmalloc(g->n * sizeof *next);
    for (uint32_t v = 0; v < g->n; v++) rank[v] = 1.0 / g->n;
    while (iters--) {
        double dangling = 0;
        memset(next, 0, g->n * sizeof *next);
        for (uint32_t v = 0; v < g->n; v++) {
            uint32_t a = g->off[v], b = g->off[v + 1];
            if (a == b) { dangling += rank[v]; continue; }
            double share = rank[v] / (b - a);
            for (; a < b; a++) next[g->adj[a]] += share;
        }
        double base = (1 - damping + damping * dangling) / g->n;
        for (uint32_t v = 0; v < g->n; v++) rank[v] = base + damping * next[v];
    }
    free(next);
}

Flow flow_new(uint32_t n, uint32_t max_edges) {
    size_t arcs = 2ul * max_edges;
    Flow f = {n, 0, xmalloc(n * 4ul), xmalloc(arcs * 4), xmalloc(arcs * 4), xmalloc(arcs * 8)};
    memset(f.head, 0xff, n * 4ul);
    return f;
}
static void arc(Flow *f, uint32_t u, uint32_t v, uint64_t cap) {
    uint32_t i = f->m++;
    f->to[i] = v; f->cap[i] = cap; f->next[i] = f->head[u]; f->head[u] = i;
}
void flow_add(Flow *f, uint32_t u, uint32_t v, uint64_t cap) { arc(f, u, v, cap); arc(f, v, u, 0); }
void flow_free(Flow *f) { free(f->head); free(f->next); free(f->to); free(f->cap); }

uint64_t dinic(Flow *f, uint32_t s, uint32_t t) {
    size_t bytes = f->n * 4ul;
    uint32_t *level = xmalloc(bytes), *q = xmalloc(bytes), *cur = xmalloc(bytes), *path = xmalloc(bytes);
    uint64_t total = 0;
    while (s != t) {
        memset(level, 0xff, bytes);
        uint32_t head = 0, tail = 1;
        level[s] = 0; q[0] = s;
        while (head < tail && level[t] == UNSEEN) {
            uint32_t v = q[head++];
            for (uint32_t a = f->head[v]; a != UNSEEN; a = f->next[a])
                if (f->cap[a] && level[f->to[a]] == UNSEEN) {
                    level[f->to[a]] = level[v] + 1;
                    q[tail++] = f->to[a];
                }
        }
        if (level[t] == UNSEEN) break;
        memcpy(cur, f->head, bytes);
        /* Blocking flow: walk one path, retreat on dead ends. */
        uint32_t len = 0, v = s;
        for (;;) {
            if (v == t) {
                uint64_t push = INF64;
                uint32_t cut = 0;
                for (uint32_t i = 0; i < len; i++)
                    if (f->cap[path[i]] < push) { push = f->cap[path[i]]; cut = i; }
                for (uint32_t i = 0; i < len; i++) { f->cap[path[i]] -= push; f->cap[path[i] ^ 1] += push; }
                total += push;
                len = cut;
                v = f->to[path[cut] ^ 1];
            }
            uint32_t a = cur[v];
            while (a != UNSEEN && !(f->cap[a] && level[f->to[a]] == level[v] + 1)) a = f->next[a];
            cur[v] = a;
            if (a != UNSEEN) { path[len++] = a; v = f->to[a]; }
            else if (v == s) break;
            else { v = f->to[path[--len] ^ 1]; cur[v] = f->next[cur[v]]; }
        }
    }
    free(level); free(q); free(cur); free(path);
    return total;
}
