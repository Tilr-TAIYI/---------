#pragma once

#include <cstddef>

constexpr int GRID_SIZE = 17;
constexpr int MAX_NPCS = 7;
constexpr int S = 6;
constexpr int REGION_COUNT = 5;

struct Position {
    int row;
    int col;
};

struct NpcInfo {
    int id;
    Position pos;
};

struct RegionStat {
    int id;
    int enter;
    int leave;
    int gold_generated;
    int gold_collected;
    int gold_remaining;
    int occupants;
};

struct Snapshot {
    int window_begin;
    int window_end;
    RegionStat regions[REGION_COUNT];
};

struct GameInput {
    int round;
    int grid[GRID_SIZE][GRID_SIZE];
    Position my_units[2];
    int my_units_gold[2];
    int gold_opp;
    Position visible_enemies[2];
    int num_visible_npcs;
    NpcInfo visible_npcs[MAX_NPCS];
    int snapshot_valid;
    Snapshot snapshot;
};

struct GameOutput {
    int actions[S];
    int k;
    int order;
    int vp;
};

static_assert(sizeof(Position) == 8, "Position ABI mismatch");
static_assert(sizeof(NpcInfo) == 12, "NpcInfo ABI mismatch");
static_assert(sizeof(RegionStat) == 28, "RegionStat ABI mismatch");
static_assert(sizeof(Snapshot) == 148, "Snapshot ABI mismatch");
static_assert(sizeof(GameInput) == 1444, "GameInput ABI mismatch");
static_assert(sizeof(GameOutput) == 36, "GameOutput ABI mismatch");
static_assert(offsetof(GameInput, grid) == 4, "GameInput.grid offset mismatch");
static_assert(offsetof(GameInput, my_units) == 1160, "GameInput.my_units offset mismatch");
static_assert(offsetof(GameInput, snapshot) == 1296, "GameInput.snapshot offset mismatch");
static_assert(offsetof(GameOutput, k) == 24, "GameOutput.k offset mismatch");

extern "C" GameOutput moveDecision(const GameInput* input);
