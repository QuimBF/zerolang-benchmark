# Plan: what C and zerolang bytes cost, written by agents, on 6 algorithms (after Fable's review)

## Questions, fixed before the run
- Q1 speed: time of the bytes over time of C, per model, after authoring and after optimising.
- Q2 gain: time before optimising over time after, per language and model.
- Q3 cost: thinking tokens, output tokens, wall time and USD for each correct solution.
- Main metric: geometric mean over the 6 tasks of the per-task ratio. A failed solution ranks last.
- What 1 run per cell supports: whether each solution works, its speed against the reference, and which language is faster overall. Size of the gap, per-task verdicts, Opus vs Sonnet: not supported.

## Tasks (one agent = one task)
- Dijkstra, quicksort, Tarjan SCC, PageRank, Kruskal, embedding similarity (top-10 cosine).
- Each task gets a fixed C ABI: pointers plus scratch memory, no libc, outputs with stated bounds.
- zerolang only accepts integer and float32 SSE (verified: double, AVX and FMA refused), so PageRank uses float32 in both languages.
- Embeddings: 1M x 128 vectors, 100 queries. int8/float16 shortcuts forbidden in the task text.

## Agents (48)
- 6 tasks x 2 models (Opus 5.5 and Sonnet 5.5, both high) x 2 languages x 2 roles (author, optimiser of its own model's author).
- `claude -p`, no settings, hooks or MCP. System prompt and task written in `.convo`, rendered offline with the convo library.
- Tools: read and write in its own folder, `./check` and `./bench`. `./bench` only for optimisers.
- No access to my reference code: the harness is a prebuilt object that only exports `main`, and nothing else is mounted.
- Instruction set as in real use (your decision): C is built with `-O2 -march=native` and may use intrinsics, AVX-512 included; bytes are held to what `zero lint` accepts (integer and float32 SSE). The gap is part of what is measured and is stated next to every result, especially embeddings, where SIMD width weighs most. Both sides get the CPU's feature list and the lint limit in their task text.
- Agents start in random order. No money cap: runs use your subscription through the OAuth login `claude -p` already has (no API key, no other harness).
- An agent cut off by the subscription's usage limit is rerun from the start; it is not counted as a failure.

## Correctness
- Small random inputs against a simple oracle, large shapes against my reference, guard pages, a check of callee-saved registers.
- Per-task rules: exact distances; sort compared exactly; SCC compared as a partition; Kruskal weight and edge count; PageRank within relative 1e-5; embeddings distinct ids, NaN fails, tolerance 2e-5.
- 5 planted bugs per task that the check must catch.
- The bench rechecks the output on every run and refills the buffers, so caching results does not pay.

## Measurement
- gcc 16.2 at a pinned image digest, a static binary built once, the same file run native and in Docker.
- Before each run I list what is running and ask you before stopping anything.
- One launch per task, at least 5 launches, native and Docker alternating, implementations in shuffled order.
- Log CPU frequency, other CPUs, SMT sibling, GPU and wait for the core, per launch. A launch is rejected on its own, not the whole run.
- Tokens: thinking tokens are exact. Code tokens are an estimate, split by the length of Write/Edit calls.

## Order and cost
- Pilot first: the hardest cell, bytes PageRank, Opus. I report its tokens and how much of the usage window it took before the other 47.
- USD in the results is the list-price equivalent `claude -p` reports, for comparing agents; it is not charged.

## Deliverables
- Public repo QuimBF: code, prompts, per-agent metrics (no raw thinking text), native and Docker tables, README with authorship and reviews.

## Decisions for you
- Decided: 48 agents, no replicates (a later iteration may add them).
- Usage guard: `claude -p` reports the 5-hour and 7-day usage windows. Before each agent: 5-hour window over 80% means wait for its reset; 7-day window over the limit you set means stop and tell you. Proposed limit: 70%.
- Up to 6 agents think and write at once; the code they run does not run in parallel (your decision): `./check` and `./bench` take one machine-wide lock, so only one runs at a time, always on core 2. An optimiser starts as soon as its author has a correct solution.
- Time spent waiting for the lock is logged per agent and taken out of its working time, so a busy queue does not make an agent look slow.
- The final benchmark still runs alone, after all agents, monitored.
