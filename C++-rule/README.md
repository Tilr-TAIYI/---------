# GoldRush v0.1 C++ strategies

`player.cpp` builds two deterministic, allocation-free strategies against the official
`game_api.h` ABI:

- `make player-balanced.so`: bounded path enumeration, joint step allocation and risk/reward scoring.
- `make player-fast.so`: fixed 3+3 allocation and constant-size greedy scoring.
- `make player.so`: copy the selected balanced build to the submission filename.
- `make test`: run legality, reset, edge-case, 500-round fuzz and 100,000-call benchmarks.

The checked-in `player-balanced.so` and `player-fast.so` were rebuilt from the current
source with GCC 13 on Linux x86-64. `player.so` is the byte-identical balanced build and
is the provisional offline submission candidate; online A/B testing has not yet selected
a final winner.

| File | Bytes | SHA-256 |
|---|---:|---|
| `player-balanced.so` | 32,680 | `f2e23f1f00156958beb82870d92d1c9016ff96209bfd084fb259ef56a63a7389` |
| `player-fast.so` | 20,192 | `f2bcc759d8c333b7c03858afeec3f107c9bc45ebc300488cba635c23262c3f8f` |
| `player.so` | 32,680 | `f2e23f1f00156958beb82870d92d1c9016ff96209bfd084fb259ef56a63a7389` |

For version retention, completed historical versions keep only their submission `.so`.
DLLs, EXEs, test executables, and duplicate source snapshots are disposable build outputs;
the active development version keeps the canonical source, ABI header, Makefile, and tests.

The strategy remembers only fixed-capacity state. Known-map masks may improve distance
scoring after visible observations identify one template, but unseen-cell legality always
uses only observed terrain and treats fog as explorable. Both variants jointly simulate the
selected execution order and replace colliding steps with `stay` while continuing later
steps from the actual position. Balanced joint scoring also consumes one shared decreasing
gold balance when both units enter the same cell. No network access, file I/O, random
number generator, threads, exceptions or heap allocation occurs in `moveDecision`.
