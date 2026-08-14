# Task 2 Report: Fast Joint Planner

## Scope

Replaced only the `STRATEGY_FAST` planner in `C++-rule/player.cpp` and added fast
black-box regressions in `C++-rule/tests/test_player.cpp`. `Makefile` retained the Task 1
testing hook change and needed no Task 2 edit. No `.so` was built, copied, or replaced.

Final source hashes:

- `player.cpp`: `75DB47A4B13781A1E77C76893C185B35BE0AE8FBAB5FDB66EE8C50C019F35327`
- `tests/test_player.cpp`: `841B752D1DB2B2B6F9706605B67D65146E8F85EF4CE7D40D3BDD954818B0C1A5`
- `Makefile`: `33CEBEAF2E3CD04D635662B75E8B9CA65DE21F6CE5812CF01DF74D1014EE597E`

## TDD RED

The seven fast behavior tests were added before production edits. The unchanged Task 1
production source was compiled with:

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 \
  -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic \
  -DGOLDRUSH_TESTING=1 -DSTRATEGY_FAST=1 -I. \
  -o .tmp-task2-red.exe tests/test_player.cpp player.cpp
& '.\.tmp-task2-red.exe'
```

The executable failed as intended (exit 1):

```text
FAST RED: trapped unit yields all six allocated steps
FAST RED: profitable peer receives at least five real moves
FAST RED: empty frontier does not sustain a no-gain A-B-A cycle
FAST RED: high-carry unit waits while safe peer gets the route
FAST RED: high-carry unit does not use its bomb and NPC exit
FAST RED: vacating unit executes before follower enters its old cell
FAST RED: vacated-cell entry executes without rejection
Assertion failed: fast_behavior_failures == 0
```

The collision, split-gold, and profitable-reentry fixtures already passed v0.1 and remain
regressions. During GREEN, reentry collected `96` through three valid entries; the assertion
uses `>= 88`, matching the brief's exception when a plan exceeds literal `65 + 23`.

## Implementation

- Fixed pool of at most eight `Target` objects: four ranked visible/recent gold, two
  separated frontiers, one snapshot/ring target, and HOLD.
- One fixed-array BFS `DistanceField` and one deterministic six-action `Route` per
  unit-target pair. There is no beam or action-sequence enumeration.
- Enumerates target pairs, `k=0..6`, and order with canonical `k=0/6` schedules, at most
  896 combinations.
- Every combination is simulated directly in official unit order. Known walls, current
  teammate occupancy, and current visible enemies invalidate it; fast never calls
  `legalizeJoint`.
- One shared residual per touched coin cell applies repeated `ceil(65%)`; carried gold,
  one-shot visible bomb loss (10%), and visible 3+ NPC loss (5%) are updated in order.
- Score anchor is 64 per net gold. Smaller terms are target-distance delta, final 5x5
  unknown union, stagnation-scaled exploration, target separation, and no-gain cycle cost.
  Cycle/reverse/STAY costs are gated off by pickup, new final view, or target progress.
- Fast uses only fixed-capacity stack/static arrays, always returns `vp=0`, and falls back
  to six STAY actions with `k=0`, `order=1`.

## GREEN Evidence

Fast compile and run (includes seven behavior gates, cumulative-map tests, edge cases,
500-round fuzz, and 100,000 warmed timed calls):

```powershell
& 'D:\Software\Official\mingw64\bin\g++.exe' -std=c++17 -O3 \
  -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic \
  -DGOLDRUSH_TESTING=1 -DSTRATEGY_FAST=1 -I. \
  -o .tmp-task2-green.exe tests/test_player.cpp player.cpp
& '.\.tmp-task2-green.exe'
```

```text
benchmark calls=100000 median_ns=27000 p90_ns=28000 max_ns=135000 checksum=550000
all tests passed
```

Balanced regression with the same flags excluding `STRATEGY_FAST`:

```text
benchmark calls=100000 median_ns=39000 p90_ns=49000 max_ns=371000 checksum=483332
all tests passed
```

A temporary Windows production DLL (not a release artifact) was 72,996 bytes, SHA-256
`1D3DBE45539D6A43D521022083A97F91612CB1AAA89DE6686E31F24D86D2274D`, and its PE export
table contained only `moveDecision`.

## Platform Limits and Self-Review

MinGW ASan+UBSan could not link because this installation lacks `libasan` and `libubsan`:

```text
ld.exe: cannot find -lasan
ld.exe: cannot find -lubsan
```

The Windows P90 of 28 us is not the approved server `<1us` gate. Repeated scoring work was
profiled structurally and cached outside joint enumeration, improving P90 from 44 us to
28 us without reducing behavior, but GCC 14.3.1 Linux profiling, sanitizers, and the final
server performance decision remain Task 5 evidence. No intrinsics or assembly were added.

`rg` confirms `legalizeJoint` is defined and called only inside the balanced conditional.
No heap allocation, exception, random number, logging, thread, or I/O appears in the fast
decision path. All five v0.1 `.so` hashes remain byte-identical to the approved values.
