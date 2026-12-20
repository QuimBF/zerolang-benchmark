# zerolang benchmark

Esto es una **prueba del funcionamiento de [zerolang](https://github.com/vercel-labs/zerolang)**
(Vercel Labs, v0.14.0) **con un benchmark**: algoritmos de grafos y ordenación sobre entradas
grandes generadas aleatoriamente, escritos en C y, en parte, directamente en bytes x86-64 con el
toolchain `zero`.

zerolang no tiene lenguaje fuente ni compilador: el programa son bytes de máquina escritos a mano
en ficheros `.hex`, y `zero` los comprueba (`lint`, `verify-leaf`), los empaqueta (`pack`) y los
ejecuta aislados (`run-leaf`, `run-elf`). Por eso la comparación es **C compilado por gcc frente a
x86-64 escrito a mano**, no un compilador frente a otro.

## Máquina del benchmark

Solo lo que afecta a los tiempos:

- CPU: AMD Ryzen 7 8700F (Zen 4, x86_64), 8 núcleos / 16 hilos, boost hasta 5,05 GHz.
  Cada benchmark corre en un solo núcleo fijo.
- Caché: L2 1 MiB por núcleo, L3 16 MiB compartida. Los grafos (cientos de MB) no caben,
  así que BFS, DFS y Dijkstra dependen sobre todo de la memoria.
- Instrucciones: hasta AVX-512. gcc compila con `-march=native`; zerolang solo acepta SSE.
- Compilador: gcc, `-O2 -march=native` (la siguiente iteración fija gcc 16.2).

## Qué hay

| Algoritmo | C (`src/algos.c`) | Bytes zerolang (`hex/`) |
|---|:---:|:---:|
| BFS (distancias en saltos) | ✓ | ✓ `bfs.hex`, 86 B |
| DFS iterativo (preorden) | ✓ | ✓ `dfs.hex`, 77 B |
| Quicksort u64 (Hoare, pivote pseudoaleatorio) | ✓ | ✓ `quicksort.hex`, 139 B |
| Heapsort u64 | — | ✓ `heapsort.hex`, 111 B, del catálogo de zerolang |
| Dijkstra (heap binario, borrado perezoso) | ✓ | — |
| Flujo máximo, Dinic | ✓ | — |
| Propuestos: Tarjan SCC iterativo, PageRank, Kruskal MST (union-find) | ✓ | — |

Grafos: uniformes (Erdős–Rényi dirigido) y R-MAT (grados muy sesgados, parámetros de Graph500),
en CSR. Benchmark: 4.194.304 nodos y 33.554.432 aristas; quicksort: 50 millones de `u64`.

```sh
make -j8 all          # necesita gcc, make y zero (https://zerolang.ai) en el PATH
make -j8 test         # 7 grupos de tests, en -O2 y con ASan+UBSan
make bench            # tabla Markdown; bench/run.py la ejecuta vigilando CPU y GPU
```

## Cómo se ha escrito cada cosa

Todo el código lo ha escrito **un solo agente**: Claude Opus 5.5 en Claude Code. No hubo un agente por algoritmo.

| Pieza | Autor | Revisión |
|---|---|---|
| Algoritmos en C, generadores, tests, benchmark | Claude Opus 5.5 (sesión principal) | tests con oráculos independientes, sanitizers |
| `bfs.hex`, `dfs.hex`, `quicksort.hex` | Claude Opus 5.5, byte a byte, sin ensamblador | `zero lint`, `objdump`, tests, mutantes |
| `heapsort.hex` | catálogo de zerolang (`core/sort_u64`), sin modificar | `zero catalog verify`: verificado |
| Plan de la siguiente iteración | Claude Opus 5.5 | revisión adversarial de **un subagente Claude Fable 5.2**, solo lectura |

Los bytes se escribieron sin ensamblador ni compilador, como manda zerolang. `zero lint` los dio por
buenos a la primera, y el desensamblado de `objdump` coincidió instrucción a instrucción.

No se midieron los tokens ni el tiempo por algoritmo en esta iteración. La siguiente lo hace (ver abajo).

## Revisiones hechas

- **Tests con oráculos independientes** (`tests/test.c`): BFS/DFS contra certificado de distancias
  y DFS recursivo de referencia; Dijkstra contra Bellman-Ford; Kruskal contra Prim O(n²); Tarjan
  contra cierre transitivo; PageRank contra matriz densa; Dinic contra Edmonds-Karp y comprobación de
  corte mínimo = flujo; sort contra `qsort` con todas las combinaciones pequeñas y 9 formas
  adversas. Unos 108 millones de comprobaciones, todas pasan en `-O2` y con ASan+UBSan.
- **Páginas de guarda**: los bytes no los ve ASan, así que sus buffers van pegados a páginas sin
  permisos; cualquier acceso fuera de rango revienta.
- **Mutantes**: cambiar un byte de cada kernel (6 mutantes) hace fallar los tests en los 6 casos.
- **Bug real encontrado por los tests**: el primer quicksort (pivote central) era O(n²) con
  entradas "organ pipe" y no terminaba con 5M elementos. Se corrigió en C y en bytes con un pivote
  pseudoaleatorio.
- **Verificador estático de zerolang**: `zero verify-leaf` **rechaza** los tres kernels escritos
  aquí: no puede demostrar que los bucles terminan (`non-monotone-back-edge`) o hay un `push` de un
  registro no permitido en su perfil (`opcode-not-allowed`). Funcionan y pasan los tests, pero **no
  están verificados por zerolang**. El heapsort del catálogo sí pasa `zero catalog verify`.
- **`zero run-elf`** no ejecuta un binario estático de gcc: lo rechaza con `elf-relocation`.

## Resultados

Pendientes: se publicarán con la siguiente iteración, medidos con gcc 16.2, vigilando la carga de la
máquina, en nativo y en Docker.

## Siguiente iteración

Plan revisado en [`docs/next-iteration-plan.md`](docs/next-iteration-plan.md), pendiente de ejecutar:
6 algoritmos (Dijkstra, quicksort, Tarjan SCC, PageRank, Kruskal y similitud de embeddings) y 48
agentes aislados (Opus 5.5 y Sonnet 5.5 en high; autor en C, autor en bytes y un optimizador para
cada uno), con tokens de thinking, tiempo y uso por agente, prompts en convo-lang, gcc 16.2, y
tablas nativa y Docker vigiladas. `agents/` contiene el principio de ese banco de pruebas (solo
Dijkstra), con problemas conocidos que la revisión señaló y que se corregirán antes de usarlo.
El `Dockerfile` actual todavía usa el gcc de Ubuntu; se cambiará a gcc 16.2.

## Licencias

`hex/heapsort.hex` viene de zerolang, Apache-2.0 ([`hex/LICENSE-zerolang`](hex/LICENSE-zerolang)).
