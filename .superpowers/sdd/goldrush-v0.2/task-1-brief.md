# Task 1 Brief: Archive v0.1 and implement cumulative runtime state

Read `AGENTS.md` first. It is binding project context. Read the approved design and Task 1 in the implementation plan before editing.

## Scope

Only modify `C++-rule/player.cpp`, `C++-rule/tests/test_player.cpp`, and `C++-rule/Makefile`; create `C++-rule/releases/v0.1/player-balanced.so`, `C++-rule/releases/v0.1/player-fast.so`, and `.superpowers/sdd/goldrush-v0.2/task-1-report.md`.

1. Verify the current candidate hashes exactly match the two hashes in `AGENTS.md`, then archive them. The release directory must contain exactly those two `.so` files.
2. Follow strict TDD. Add a `GOLDRUSH_TESTING`-only `goldrushTestMapId()` test hook and a failing black-box test that reveals map 1 cumulatively in 17 row slices. It must stay 0 until all 289 cells have been observed, become 1 after the final slice, and reset to 0 on a new round 0 partial input.
3. Watch the test fail for the missing behavior/hook before production changes. Record the exact RED command and failure.
4. Add fixed-capacity runtime state: `known_cells`, stable round-0 `spawn[2]`, `recent_positions[2][8]`, `last_target[2]`, `stagnant_rounds[2]`, prior gold, and history indices/counts. Reset all fields. Increment `known_cells` only on first observation. Set `map_id` only when cumulative known cells equal 289 and exactly one public template survives.
5. Preserve partial-template safety: unknown cells never become walls. Do not alter balanced or fast decision algorithms in this task.
6. Make test targets compile with `-DGOLDRUSH_TESTING=1`; production `.so` targets must not.
7. Run balanced and fast Windows logic tests and Python tests if relevant. Linux is optional for this task because the cached container lacks a compiler, but do not claim Linux evidence.
8. Write the report with files changed, exact RED/GREEN evidence, hashes, and concerns. Do not commit and do not include credentials.

The working tree contains user changes and current v0.1 binaries. Preserve unrelated files. Temporary `.tmp-baseline-*.exe` files were created by the controller and may be ignored.
