/* What an agent can run on its own solution: harness check|bench [code.bin]
 * Without code.bin it tests the linked C function sssp(). */
#define _GNU_SOURCE
#include "../src/algos.h"
#include "sssp.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#ifdef LINKED
sssp_fn sssp;
#else
static sssp_fn *const sssp = NULL;
#endif
static sssp_fn *impl;
static char *code_base;
static char what[200] = "start";

static void crash(int sig, siginfo_t *si, void *ctx) {
    char buf[400];
    uint64_t ip = ((ucontext_t *)ctx)->uc_mcontext.gregs[REG_RIP], base = (uint64_t)code_base;
    int n = code_base && ip >= base && ip < base + 4096
        ? snprintf(buf, sizeof buf, "FAIL %s: signal %d at code offset 0x%lx, address %p\n", what, sig, ip - base, si->si_addr)
        : snprintf(buf, sizeof buf, "FAIL %s: signal %d outside the code bytes, address %p\n", what, sig, si->si_addr);
    _exit(write(1, buf, n) == n ? 1 : 2);
}

/* Buffer that ends at an unmapped page, so an overrun faults. */
static void *tail_guard(size_t bytes, size_t align, char **map, size_t *len) {
    size_t body = (bytes + align - 1) / align * align, pages = (body + 4095) / 4096 * 4096;
    *len = pages + 4096;
    *map = mmap(NULL, *len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (*map == MAP_FAILED || mprotect(*map + pages, 4096, PROT_NONE)) { perror("mmap"); exit(2); }
    return *map + pages - body;
}

static void check(const Graph *g, uint32_t src) {
    uint64_t *want = xmalloc(g->n * 8ul);
    HeapItem *h = xmalloc((g->m + 1ul) * sizeof *h);
    uint64_t reached = dijkstra(g, src, want, h);
    free(h);
    char *m1, *m2;
    size_t l1, l2, sb = sssp_scratch(g->n, g->m);
    uint64_t *dist = tail_guard(g->n * 8ul, 8, &m1, &l1);
    void *scratch = tail_guard(sb, 64, &m2, &l2);
    memset(dist, 0xa5, g->n * 8ul);
    memset(scratch, 0x5a, sb);
    uint32_t arg[3] = {g->n, g->m, src};
    uint64_t got = impl(g->off, g->adj, g->w, dist, scratch, arg);
    for (uint32_t v = 0; v < g->n; v++)
        if (dist[v] != want[v]) {
            printf("FAIL %s: n=%u m=%u src=%u dist[%u]=%lu, expected %lu\n", what, g->n, g->m, src, v, dist[v], want[v]);
            exit(1);
        }
    if (got != reached) { printf("FAIL %s: returned %lu, expected %lu\n", what, got, reached); exit(1); }
    munmap(m1, l1); munmap(m2, l2); free(want);
}

static void run_check(void) {
    uint64_t s = 99;
    for (int i = 0; i < 3000; i++) {
        uint32_t n = 1 + rng(&s) % (i < 1000 ? 6 : 200), m = rng(&s) % (5 * n + 1);
        Edge *e = gen_uniform(n, m, i % 3 ? 1000 : 3, rng(&s));
        Graph g = csr_build(n, m, e);
        snprintf(what, sizeof what, "random graph %d", i);
        check(&g, rng(&s) % n);
        free(e); csr_free(&g);
    }
    for (int k = 0; k < 4; k++) {
        static const char *names[] = {"uniform 256k/2M", "R-MAT 256k/2M", "path 1M", "grid 512x512"};
        uint32_t n = 1 << 18, m = 1 << 21;
        Edge *e;
        if (k == 0) e = gen_uniform(n, m, 1000, 5);
        else if (k == 1) e = gen_rmat(18, m, 1000, 5);
        else if (k == 2) {
            n = 1000000; m = n - 1; e = xmalloc(m * sizeof *e);
            for (uint32_t i = 0; i < m; i++) e[i] = (Edge){i, i + 1, 1000}; /* distances near 1e9 */
        } else {
            m = 0; e = xmalloc(4ul * n * sizeof *e);
            for (uint32_t v = 0; v < n; v++) {
                if (v % 512 != 511) { e[m++] = (Edge){v, v + 1, 1 + rng(&s) % 1000}; e[m++] = (Edge){v + 1, v, 1 + rng(&s) % 1000}; }
                if (v + 512 < n) { e[m++] = (Edge){v, v + 512, 1 + rng(&s) % 1000}; e[m++] = (Edge){v + 512, v, 1 + rng(&s) % 1000}; }
            }
        }
        Graph g = csr_build(n, m, e);
        snprintf(what, sizeof what, "%s", names[k]);
        check(&g, 0);
        check(&g, n / 2);
        free(e); csr_free(&g);
    }
    puts("PASS: 3000 small random graphs, 4 large graphs");
}

static int dcmp(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static void run_bench(void) {
    for (int k = 0; k < 2; k++) {
        uint32_t lg = 20, n = 1u << lg, m = n * 8, src = 0;
        Edge *e = k ? gen_rmat(lg, m, 1000, 77) : gen_uniform(n, m, 1000, 77);
        Graph g = csr_build(n, m, e);
        free(e);
        for (uint32_t v = 1; v < n; v++) if (g.off[v + 1] - g.off[v] > g.off[src + 1] - g.off[src]) src = v;
        snprintf(what, sizeof what, "benchmark");
        uint64_t *dist = xmalloc(n * 8ul), sb = sssp_scratch(n, m);
        void *scratch = aligned_alloc(64, sb);
        if (!scratch) { perror("aligned_alloc"); exit(2); }
        memset(scratch, 0, sb); memset(dist, 0, n * 8ul);
        uint32_t arg[3] = {n, m, src};
        double t[7];
        for (int r = 0; r < 7; r++) {
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            impl(g.off, g.adj, g.w, dist, scratch, arg);
            clock_gettime(CLOCK_MONOTONIC, &b);
            t[r] = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6;
        }
        qsort(t, 7, sizeof *t, dcmp);
        printf("%s 1M nodes, 8M edges: median %.1f ms, min %.1f ms\n", k ? "R-MAT  " : "uniform", t[3], t[0]);
        free(dist); free(scratch); csr_free(&g);
    }
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 2) impl = (sssp_fn *)(code_base = load_code(argv[2]));
    else impl = sssp;
    if (!impl) return 2;
#ifndef __SANITIZE_ADDRESS__
    static char alt[65536]; /* the code's own stack may be what is broken */
    sigaltstack(&(stack_t){.ss_sp = alt, .ss_size = sizeof alt}, NULL);
    struct sigaction sa = {.sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK};
    int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP};
    for (int i = 0; i < 5; i++) sigaction(sigs[i], &sa, NULL);
#endif
    if (!strcmp(argv[1], "check")) run_check(); else run_bench();
    return 0;
}
