# Task 2 Brief: Replace fast fixed 3+3 greedy planner

Read `AGENTS.md`, the approved v0.2 design, and Task 2 of the implementation plan first. Task 1 is the shared runtime dependency; do not remove its cumulative terrain or history fields.

## Scope

Modify only `C++-rule/player.cpp`, `C++-rule/tests/test_player.cpp`, and, if required for test/sanitizer targets, `C++-rule/Makefile`. Write `.superpowers/sdd/goldrush-v0.2/task-2-report.md`. Do not modify balanced behavior except shared helpers that preserve all balanced tests. Do not rebuild or replace release `.so` files in this task.

## TDD behavior gates

Before production changes, add focused fast-only tests and watch them fail for v0.1 behavior:

1. Unit 0 trapped at `(0,0)` by walls `(0,1)` and `(1,0)`; unit 1 at `(8,2)` with 1000 gold at `(8,7)`: require `k==0` and at least five non-STAY unit-1 actions.
2. Crossing/intersecting routes: exact official simulation has zero wall/teammate rejection and output is not repaired into an allocated all-STAY slice when a safe neighbor exists.
3. Empty/fog-frontier sequence for rounds 0-9: no unit may produce a no-gain endpoint A-B-A pattern for more than two consecutive decisions.
4. A high-carry unit whose only exit is a bomb or 3+ NPC risk may receive zero steps while the safe peer receives at least five.
5. Two separated high-gold targets: both units collect and do not double-count shared residual gold.
6. Vacated-cell scenario: choose the order that lets the later unit enter the earlier unit's old cell without rejection.
7. A 100-gold two-cell corridor permits profitable re-entry with literal shared pickup `65 + 23 = 88` when no better plan exists.

Tests assert exported behavior using the real six-step simulator. Do not assert private scores or implementation text.

## Production design

- Use fixed-capacity arrays only. No heap, exceptions, I/O, randomness, threads, or logs.
- Fast has at most eight targets: up to four visible/recent gold targets, two separated frontier targets, one low-weight snapshot/ring target, and one HOLD/IDLE.
- Use online fixed-array BFS that blocks known walls and allows unknown cells. Generate exactly one deterministic six-action route macro per unit-target pair. No beam search.
- Enumerate target pair, `k=0..6`, and order; canonicalize duplicate zero/six-step schedules. At most 896 joint combinations.
- Simulate six actions in official order. Reject wall, current teammate occupancy, and current visible enemy actions; never select then call `legalizeJoint`.
- Shared simulation must use one residual balance per touched coin cell with repeated `ceil(65%)`, update carried gold, and model visible bomb and 3+ NPC loss/risk.
- Use state-delta scoring: actual net gold dominates; target-distance improvement, final 5x5 unknown union, and stagnation escape are smaller. No per-step absolute center/territory/snapshot reward.
- Penalize immediate reverse, recent endpoint, and A-B-A only when there is no pickup, no new final view, and no target progress. Preserve profitable repeated pickup.
- Dynamic allocation must naturally allow `k=0/6`. Fast always returns `vp=0`.
- If no plan is valid, return `[STAY x6], k=0, order=1, vp=0`.

## Performance

Behavior gates are mandatory. The latest approved target is server P90 `<1us` over 100,000 warmed calls. First implement portable C++ and profile. Intrinsics or a small architecture-specific assembly hot path are allowed only with measured evidence, a portable fallback, and later competition-server ABI verification. Do not weaken behavior to meet timing.

## Verification and report

Record exact RED command/failures before production edits, then GREEN commands and output. Run fast and balanced C++ suites, 500-round fuzz, 100,000 calls, production export check, and any available sanitizers. The controller currently has no compiler-equipped Linux image, so state platform evidence precisely. Self-review for forbidden balanced changes and `legalizeJoint` use. Do not commit or include credentials.

## Controller handoff

- Task 1 is approved; preserve its cumulative terrain, `known_cells`, spawn, endpoint ring, target, previous-gold, stagnation, and rollback-reset state.
- Use `D:\Software\Official\mingw64\bin\g++.exe` for the required local RED/GREEN evidence. Final Linux/server verification remains Task 5.
- `player.so`, the root candidate `.so` files, and `C++-rule/releases/v0.1/` are out of scope and must remain byte-identical.
- The Git worktree is intentionally dirty and `.git` locking is unreliable; do not commit, reset, clean, or revert unrelated changes. The report plus controller hashes form the review boundary.
