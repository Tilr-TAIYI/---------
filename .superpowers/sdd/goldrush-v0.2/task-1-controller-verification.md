# Task 1 Controller Verification

## Base hashes

```text
C++-rule/player.cpp 284EE81909F0104D0C18AEE98568C7E188231FC272CF2679E59F277D48219EAF
C++-rule/tests/test_player.cpp E6845FC3536FEBC126C7D7F6B2D90925AC34FBBA27EAF1C1F62C4FEDB1A3F781
C++-rule/Makefile 03A2B2312C31238D58757A22E2453BE823B36BA2C247CED25CD9F4F074152918
```

## Head hashes

```text
C++-rule/player.cpp E43C88A74979EBBAFEE210D193FFDA8017D47AAEDF641A68575C646010656C22
C++-rule/tests/test_player.cpp 42AA10C4CB7FA41D4651A26B3337CDDAF0256EF6BB4F590CC4BC35B489F80C36
C++-rule/Makefile 33CEBEAF2E3CD04D635662B75E8B9CA65DE21F6CE5812CF01DF74D1014EE597E
```

## Controller rerun

MinGW C++17 with `-O3 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -DGOLDRUSH_TESTING=1`:

```text
balanced: 100000 calls, median 41us, P90 52us, max 369us; all tests passed
fast: 100000 calls, median 0us, P90 1us, max 125us; all tests passed
```

Production shared build without `GOLDRUSH_TESTING` succeeded. Relevant global symbols:

```text
00000001cfa642f0 T moveDecision
```

`goldrushTestMapId` is absent from the production export table.

Archive directory contains exactly `player-balanced.so` and `player-fast.so`; their hashes match `AGENTS.md`.

Linux compilation is not claimed: the cached Ubuntu image lacks a compiler and registry access was unavailable.

## Review source

This repository index contains the pre-task versions of the three tracked C++ files. Review the complete task diff with:

```text
git diff -U8 -- C++-rule/player.cpp C++-rule/tests/test_player.cpp C++-rule/Makefile
```

The review must remain read-only.
