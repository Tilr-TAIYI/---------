# Repository Guidelines

## Active Objective & Resume Point

The current frozen candidate is fast v0.2 at
`C++-rule/releases/v0.2/player-fast.so`. The user owns all website and real-server testing;
agents only implement, optimize, build local Linux `.so` candidates, and analyze logs returned
by the user. Do not connect to the competition server or website unless the user explicitly
changes this rule again. Balanced v0.2 has not started. Do not resume the old Task 2/Task 3
workflow automatically; first use the user's returned v0.2 logs and current direction.

The approved design and unfinished historical plan remain at
`docs/superpowers/specs/2026-08-13-goldrush-v0.2-strategy-design.md` and
`docs/superpowers/plans/2026-08-13-goldrush-v0.2-implementation.md`. The authoritative
implementation evidence is `.superpowers/sdd/goldrush-v0.2/progress.md`.

Current v0.1 artifacts:

- `player-balanced.so`: SHA-256 `f2e23f1f00156958beb82870d92d1c9016ff96209bfd084fb259ef56a63a7389`
- `player-fast.so`: SHA-256 `f2bcc759d8c333b7c03858afeec3f107c9bc45ebc300488cba635c23262c3f8f`
- `player.so` is still byte-identical to v0.1 balanced and is not the recommended online version.

Current v0.2 fast candidate:

- `releases/v0.2/player-fast.so`: SHA-256
  `c6cd773cd3eb664d5b8dfd60be6b7df27f4c039f6bf0274a7d259d2334cb060e`
- Linux ELF64 x86-64, 36,632 bytes, only `moveDecision` exported, built locally with Ubuntu
  GCC 13.3.0. It has not been tested on the competition server.

## Project Structure & Module Organization

- `C++-rule/` contains the active C++17 strategy, official ABI header, Makefile, Linux `.so` candidates, and `tests/test_player.cpp`.
- `tools/` contains Python replay, analysis, map, and ABI utilities; tests live in `tools/tests/`.
- `aitreelog/v0/` records versions and downloaded matches. Store test matches in `testlog/`, using names such as `v02balancedbo1.log`; classify them from the JSON header and map matrix, not the filename.
- `opponent_games/` contains archived NDJSON replays, indexes, maps, and reports. `mappool/` and competition documents are reference assets.
- Historical strategy releases must contain only `.so` files, for example `C++-rule/releases/v0.1/`.

This is primarily a C++17 project. Python only supports replay analysis, map calibration,
and ABI smoke testing; it is not the submitted strategy implementation.

## Game & Strategy Constraints

The official ABI is fixed: a 17x17 grid, two friendly units sharing six actions,
`k in [0,6]`, two execution orders, and optional vision purchase. Preserve
`GameInput=1444` and `GameOutput=36`. Unknown cells are explorable; only observed walls
block moves. Reset every persistent field on round 0 or round rollback.

v0.2 balanced uses cumulative terrain, target assignment, and a fixed-width joint six-step
beam. v0.2 fast uses a small fixed target pool, BFS route macros, dynamic `k=0..6`, and
constant-size joint evaluation. Both model shared decreasing gold, friendly occupancy/order,
bombs, NPC risk, and no-gain cycles. Plans must be legal as generated; never select a
collision and repair it afterward with `STAY`.

The latest approved fast target is server P90 `<1us`. Treat it as a measured optimization
goal, not a reason to weaken behavior. Evaluate intrinsics or small architecture-specific
assembly only after profiling identifies a hot path; retain portable C++ and verify the ABI
on the competition server.

## Established Evidence

The six logs in `aitreelog/v0/testlog/` contain four actual balanced games (maps 1/2/2/3,
1 win and 3 losses, aggregate 6374:6620) and two actual fast games (maps 2/3, 0 wins and
2 losses, aggregate 1264:3264). `v01fastbo1.log` is actually balanced/map 3. There is no
fast/map-1 sample.

Confirmed v0.1 defects are structural: balanced normally restricts allocation to `k=2..4`,
plans units separately, and legalizes collisions after selection; fast fixes `3+3` and
ignores its peer during greedy planning. Both repeatedly reward absolute center/region
position, lack endpoint-cycle memory, and require all 289 cells in one round before using
a map template. Fast map 3 exhibited a 145-round two-cell loop; fast map 2 had 18 rounds
where both endpoints remained unchanged. Tests must catch useful-but-legal failures, not
only ABI validity.

## Build, Test, and Development Commands

Run C++ commands from `C++-rule/` in a Linux x86-64 environment:

```sh
make all            # build balanced and fast candidates
make balanced       # build player-balanced.so
make fast           # build player-fast.so
make test           # compile and run both C++ test variants
make clean          # remove current generated build artifacts
```

From the repository root, run Python validation with:

```sh
python -m unittest discover -s tools/tests -p "test_*.py"
python tools/replay_smoke.py --help
```

Submissions must be ELF64 x86-64, under 16 MB, exporting only `moveDecision`.

## Coding Style & Naming Conventions

Use four-space indentation and ASCII unless an existing document is Chinese. C++ uses `camelCase` functions, `PascalCase` structs, and uppercase constants. Keep strategy state fixed-capacity: no heap allocation, exceptions, randomness, threads, logging, or I/O inside `moveDecision`. Python follows PEP 8 and uses `snake_case`. Prefer structured parsers over ad hoc text handling.

## Testing Guidelines

Add a failing behavioral regression before changing strategy logic. Exercise the ABI and official six-step semantics, including `k`, `order`, collisions, shared gold, fog, resets, and 500-round fuzz input. Run both strategy tests; performance changes require 100,000 warmed calls with median, P90, and maximum reported.

Required v0.2 regressions cover: a trapped unit yielding at least five steps to its peer,
active safe `STAY`, no post-selection collision repair, no no-gain A-B-A loop, profitable
coin re-entry, vacated-cell order, separated exploration frontiers, cumulative 289-cell map
recognition, and byte-deterministic reset. Run Linux ASan+UBSan and replay each available
real strategy/map sample. Offline replay cannot establish win rate.

The user performs server validation, web uploads, and self-baseline games. Returned logs follow names such as
`v02balancedbo1.log` and `v02fastbo2.log`, but classification always trusts file content.

## Commit & Pull Request Guidelines

No stable convention can be inferred from current history. Use imperative Conventional Commit subjects, such as `feat: add joint fast planner` or `test: cover no-gain cycles`. Pull requests should describe behavior, tests and benchmarks, affected maps, `.so` hashes, and replay limitations. Do not claim win-rate improvement without official matches.

## Security & Release Hygiene

Never commit login keys, passwords, cookies, or SSH credentials. Use only authorized login paths and public replay data. Preserve user-provided logs and unrelated working-tree changes. Keep temporary DLLs, EXEs, sanitizer binaries, and test executables out of release directories.

Historical completed versions keep only `.so` files. The active version keeps one canonical
`player.cpp`, `game_api.h`, Makefile, and test sources. Do not replace `player.so` until
official self-baseline evidence selects balanced or fast. Stop online testing on a program
or legality failure, or after at least ten games below 40% win rate. Do not claim improvement
from insufficient samples.
