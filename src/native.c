#include "algos.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

void *load_code(const char *path) {
    enum { CAP = 4096 };
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    void *p = mmap(NULL, CAP, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(1); }
    size_t n = fread(p, 1, CAP, f);
    if (n == 0 || n == CAP) { fprintf(stderr, "%s: empty or too big\n", path); exit(1); }
    fclose(f);
    if (mprotect(p, CAP, PROT_READ | PROT_EXEC)) { perror("mprotect"); exit(1); }
    return p;
}
