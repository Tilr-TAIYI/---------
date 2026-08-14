# GoldRush C++ strategies

`player.cpp` is the canonical C++17 strategy source. It builds deterministic,
fixed-capacity balanced and fast variants against the official `game_api.h` ABI.

## Current state

The source contains the frozen v0.2 fast joint planner and the existing balanced strategy.
The user owns website and competition-server validation; the v0.2 candidate has only local
build and test evidence.

| Artifact | Status | SHA-256 |
|---|---|---|
| `releases/v0.2/player-fast.so` | Frozen v0.2 fast candidate | `c6cd773cd3eb664d5b8dfd60be6b7df27f4c039f6bf0274a7d259d2334cb060e` |
| `player-balanced.so` | v0.1 balanced | `f2e23f1f00156958beb82870d92d1c9016ff96209bfd084fb259ef56a63a7389` |
| `player-fast.so` | v0.1 fast | `f2bcc759d8c333b7c03858afeec3f107c9bc45ebc300488cba635c23262c3f8f` |
| `player.so` | v0.1 balanced; not the recommended online candidate | `f2e23f1f00156958beb82870d92d1c9016ff96209bfd084fb259ef56a63a7389` |

Balanced v0.2 has not started. Do not replace `player.so` until official self-baseline
evidence selects a strategy.

## Build and test

Run these commands from `C++-rule/` in a Linux x86-64 environment:

```sh
make all
make balanced
make fast
make test
make clean
```

`make test` runs behavioral, reset, fuzz, and 100,000-call benchmark coverage for both
variants. Submission artifacts must be ELF64 x86-64, smaller than 16 MB, and export only
`moveDecision`.

## Release hygiene

Completed historical releases contain only submission `.so` files. DLLs, EXEs, test
executables, package caches, and duplicate source snapshots are disposable local outputs.
Keep the active canonical `player.cpp`, `game_api.h`, Makefile, and test sources together in
this directory.
