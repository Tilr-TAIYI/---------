# Task 2 Review Package

## Requirements

- Task brief: `.superpowers/sdd/goldrush-v0.2/task-2-brief.md`
- Approved design: `docs/superpowers/specs/2026-08-13-goldrush-v0.2-strategy-design.md`
- Implementation report: `.superpowers/sdd/goldrush-v0.2/task-2-report.md`

Review the current full files, not a git commit diff, because the worktree predates a usable
review boundary and Task 1 is already approved:

- `C++-rule/player.cpp`
- `C++-rule/tests/test_player.cpp`
- `C++-rule/Makefile`

Task 2 base hashes are recorded in `.superpowers/sdd/goldrush-v0.2/progress.md`.

## Controller Verification

Windows MinGW fresh rerun after implementation:

```text
fast:     100000 calls, median 29us, P90 30us, max 175us, all tests passed
balanced: 100000 calls, median 41us, P90 42us, max 370us, all tests passed
```

The fast production DLL exports only `moveDecision`. Root `player-balanced.so`,
`player-fast.so`, and `player.so` retain the v0.1 hashes. Windows evidence does not satisfy
the final Linux/server gate, and the measured fast P90 is currently far above the approved
server target `<1us`.

## Review Contract

Report findings first, ordered Critical/Important/Minor, with file and line references.
Explicitly assess:

1. All seven black-box fixtures genuinely test their named behavior and official execution.
2. Target pool caps, BFS behavior, one deterministic route per unit-target, and at most 896
   canonical combinations.
3. Correct route prefix indexing for `k/order`, especially when a unit executes second.
4. Exact shared residual gold, bomb, NPC, enemy, teammate, and vacated-cell semantics.
5. No selected-plan collision repair and no fast call to `legalizeJoint`.
6. Cycle penalty gating preserves profitable reentry while preventing no-gain A-B-A.
7. Unknown maps remain legal and fixed-capacity/no-heap/no-I/O constraints hold.
8. Balanced behavior was not changed beyond Task 1 shared state.
9. Whether performance work was sufficiently profiled under the brief, and likely hotspots
   or avoidable algorithmic work that can be optimized without weakening behavior.
10. Report accuracy, ABI/export scope, and unchanged historical `.so` artifacts.

End with separate Spec Compliance and Code Quality verdicts. Do not modify files.
