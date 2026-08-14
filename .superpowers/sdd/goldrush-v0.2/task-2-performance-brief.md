# Task 2 Performance Investigation Brief

This is a read-only performance/design investigation. Do not modify any repository file,
build release `.so` files, use credentials, or contact the game website.

## Context

- Current fast implementation: `C++-rule/player.cpp` under `STRATEGY_FAST`.
- Tests/benchmark fixture: `C++-rule/tests/test_player.cpp`.
- Requirements: `.superpowers/sdd/goldrush-v0.2/task-2-brief.md`.
- Approved design: `docs/superpowers/specs/2026-08-13-goldrush-v0.2-strategy-design.md`.
- Current fresh MinGW result: median 29us, P90 30us over 100,000 calls.
- Previous v0.1 fast was approximately 0-1us locally but lacked joint behavior.
- User reports a leaderboard implementation around 200ns P90. Treat this as an ambitious
  reference, not verified evidence or a reason to weaken behavior.

## Questions To Answer

1. Establish an operation-count/call-graph cost model for `runtime.observe`, `buildTargets`,
   per-target BFS, route construction, and the target-pair/k/order enumeration.
2. Identify likely hotspots from source and, if local tooling supports it, produce actual
   profile evidence. Clearly distinguish measurements from estimates.
3. Propose three optimization levels:
   - portable C++ only;
   - GCC/Clang x86-64 intrinsics or compiler extensions with portable fallback;
   - narrowly scoped handwritten assembly only where profiling proves value.
4. For each proposal estimate complexity, correctness risk, and likely latency range. Explain
   whether 200ns is plausible with the current behavioral contract and 289-cell observations.
5. Look specifically for ways to avoid repeated full BFS, 896 full six-step simulations,
   view-overlap loops, touched-cell searches, and redundant target/route pair evaluation while
   preserving all seven behavior gates, dynamic k/order, shared residual gold, and legality.
6. Consider data layout, packed/bitset terrain and views, precomputed neighbors, map-template
   distance tables after recognition, incremental observation/frontier state, dominance and
   safe branch-and-bound, route-prefix transition summaries, and PGO/LTO/native tuning.
7. For any assembly/intrinsics idea, give the exact tiny interface, required CPU feature,
   dispatch/compile guard, portable fallback, and a differential-test plan.
8. Recommend a measurement plan on GCC 14.3.1 Linux: warmed calls, distribution, perf counters,
   representative inputs rather than only the trivial benchmark fixture, and binary/ABI checks.

## Hard Constraints

- Preserve fixed-capacity/no-heap/no-I/O strategy behavior and the official ABI.
- Do not propose replacing exact joint legality/gold/risk simulation with an approximation that
  can change selected behavior without an explicit A/B design and tests.
- Intrinsics/assembly are downstream of profiling evidence. Portable C++ remains authoritative.
- Do not write code. Return a concise technical report with prioritized next experiments.
