#include <stdint.h>
/* Single-source shortest paths, the one task given to all four agents.
 * arg = {n, m, src}. Edges of v are adj[off[v]..off[v+1]), weights w in 1..1000.
 * Writes dist[0..n), UINT64_MAX for unreachable nodes. Returns nodes reached.
 * scratch: 32*(n+m)+65536 bytes, 64-byte aligned, contents undefined. */
typedef uint64_t sssp_fn(const uint32_t *off, const uint32_t *adj, const uint32_t *w,
                         uint64_t *dist, void *scratch, const uint32_t *arg);
static inline uint64_t sssp_scratch(uint32_t n, uint32_t m) { return 32ul * ((uint64_t)n + m) + 65536; }
