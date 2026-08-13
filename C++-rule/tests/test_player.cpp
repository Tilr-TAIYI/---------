#include "game_api.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>

namespace {

GameInput baseInput(int round) {
    GameInput input{};
    input.round = round;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) input.grid[row][col] = -5;
    }
    input.my_units[0] = {0, 0};
    input.my_units[1] = {16, 16};
    input.visible_enemies[0] = {-1, -1};
    input.visible_enemies[1] = {-1, -1};
    for (auto& npc : input.visible_npcs) npc.pos = {-1, -1};
    input.snapshot.window_begin = -1;
    return input;
}

void reveal(GameInput& input, Position center, int radius) {
    for (int row = std::max(0, center.row - radius); row <= std::min(16, center.row + radius); ++row) {
        for (int col = std::max(0, center.col - radius); col <= std::min(16, center.col + radius); ++col) {
            if (input.grid[row][col] == -5) input.grid[row][col] = 0;
        }
    }
}

void checkOutput(const GameOutput& output) {
    for (int action : output.actions) assert(action >= 0 && action <= 4);
    assert(output.k >= 0 && output.k <= 6);
    assert(output.order == 0 || output.order == 1);
    assert(output.vp >= 0 && output.vp <= 2);
}

bool sameOutput(const GameOutput& left, const GameOutput& right) {
    return std::memcmp(&left, &right, sizeof(GameOutput)) == 0;
}

bool samePosition(Position left, Position right) {
    return left.row == right.row && left.col == right.col;
}

struct Execution {
    Position final_positions[2];
    int rejected_moves;
    int gold_collected;
};

// The rules execute one unit's allocated moves in order; an illegal move is skipped.
Execution executeOfficially(const GameInput& input, const GameOutput& output) {
    Execution execution{{input.my_units[0], input.my_units[1]}, 0, 0};
    int gold[GRID_SIZE][GRID_SIZE];
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            gold[row][col] = input.grid[row][col] > 0 ? input.grid[row][col] : 0;
        }
    }
    const int dr[4] = {-1, 1, 0, 0};
    const int dc[4] = {0, 0, -1, 1};
    int starts[2] = {0, output.k};
    int ends[2] = {output.k, S};
    for (int phase = 0; phase < 2; ++phase) {
        int unit = phase == 0 ? output.order : 1 - output.order;
        for (int i = starts[unit]; i < ends[unit]; ++i) {
            int action = output.actions[i];
            if (action == 4) continue;
            Position next{execution.final_positions[unit].row + dr[action],
                          execution.final_positions[unit].col + dc[action]};
            bool outside = next.row < 0 || next.row >= GRID_SIZE || next.col < 0 || next.col >= GRID_SIZE;
            bool wall = !outside && input.grid[next.row][next.col] == -1;
            if (outside || wall || samePosition(next, execution.final_positions[1 - unit])) {
                ++execution.rejected_moves;
            } else {
                execution.final_positions[unit] = next;
                int& remaining = gold[next.row][next.col];
                if (remaining > 0) {
                    int taken = (65 * remaining + 99) / 100;
                    if (taken > remaining) taken = remaining;
                    remaining -= taken;
                    execution.gold_collected += taken;
                }
            }
        }
    }
    return execution;
}

void copyTemplateOneExcept(GameInput& input, Position hidden) {
    constexpr const char* rows[GRID_SIZE] = {
        "00010000000001000", "00000000000000000", "01100000000000110",
        "10010000000001001", "00001000000010000", "00000100000100000",
        "00010000000001000", "00000001010000000", "00001010001010000",
        "00000001010000000", "00010000000001000", "00000100000100000",
        "00001000000010000", "10010000000001001", "01100000000000110",
        "00000000000000000", "00010000000001000",
    };
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            input.grid[row][col] = rows[row][col] == '1' ? -1 : 0;
        }
    }
    input.grid[hidden.row][hidden.col] = -5;
}

void regressionCases() {
    // A template must not turn a fogged cell into a wall: (0,3) is passable on this unseen map.
    auto unknown_map = baseInput(0);
    unknown_map.my_units[0] = {0, 2};
    unknown_map.my_units[1] = {16, 16};
    copyTemplateOneExcept(unknown_map, {0, 3});
    unknown_map.grid[0][7] = 1000;
    GameOutput unknown_map_output = moveDecision(&unknown_map);
    checkOutput(unknown_map_output);
#ifndef STRATEGY_FAST
    // The observed direct distance is five moves, so the gold deserves the five-step allocation.
    assert(unknown_map_output.k == 5);
#else
    assert(unknown_map_output.actions[0] == 3);
#endif

    // A fresh round zero must erase every remembered observation and produce the same decision.
    auto fresh = baseInput(0);
    fresh.my_units[0] = {7, 7};
    fresh.my_units[1] = {9, 9};
    reveal(fresh, fresh.my_units[0], 2);
    reveal(fresh, fresh.my_units[1], 2);
    fresh.grid[7][8] = 70;
    GameOutput expected_fresh = moveDecision(&fresh);
    auto noisy = baseInput(42);
    noisy.my_units[0] = {0, 0};
    noisy.my_units[1] = {16, 16};
    reveal(noisy, noisy.my_units[0], 2);
    noisy.grid[0][1] = -1;
    (void)moveDecision(&noisy);
    GameOutput reset_fresh = moveDecision(&fresh);
    assert(sameOutput(expected_fresh, reset_fresh));

    // Endpoint, mid-path, and vacated-square pressure cases must not retain impossible rewards.
    const Position unit0[3] = {{7, 7}, {7, 7}, {7, 7}};
    const Position unit1[3] = {{7, 9}, {6, 8}, {7, 9}};
    const Position gold[3] = {{7, 8}, {6, 7}, {7, 6}};
    for (int i = 0; i < 3; ++i) {
        auto collision = baseInput(0);
        collision.my_units[0] = unit0[i];
        collision.my_units[1] = unit1[i];
        reveal(collision, collision.my_units[0], 3);
        reveal(collision, collision.my_units[1], 3);
        collision.grid[gold[i].row][gold[i].col] = 1000;
        GameOutput output = moveDecision(&collision);
        checkOutput(output);
        assert(executeOfficially(collision, output).rejected_moves == 0);
    }

#ifndef STRATEGY_FAST
    // Shared cell balances decrease globally, even when the other unit enters later.
    // A stale per-unit balance double-counts (7,7), misses (7,10), and collects only 233.
    auto shared_gold = baseInput(0);
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) shared_gold.grid[row][col] = -1;
    }
    for (int row = 4; row <= 12; ++row) {
        for (int col = 4; col <= 12; ++col) shared_gold.grid[row][col] = 0;
    }
    shared_gold.my_units[0] = {8, 6};
    shared_gold.my_units[1] = {7, 9};
    shared_gold.my_units_gold[0] = 76;
    shared_gold.my_units_gold[1] = 245;
    shared_gold.gold_opp = 397;
    shared_gold.grid[5][9] = -3;
    shared_gold.grid[7][7] = 265;
    shared_gold.grid[7][10] = 30;
    GameOutput shared_output = moveDecision(&shared_gold);
    checkOutput(shared_output);
    Execution shared_execution = executeOfficially(shared_gold, shared_output);
    assert(shared_execution.rejected_moves == 0);
    assert(shared_execution.gold_collected == 253);
#endif
}

void edgeCases() {
    checkOutput(moveDecision(nullptr));
    auto input = baseInput(0);
    GameOutput first = moveDecision(&input);
    checkOutput(first);
#ifndef STRATEGY_FAST
    assert(first.vp == 1);
#else
    assert(first.vp == 0);
#endif

    reveal(input, input.my_units[0], 3);
    reveal(input, input.my_units[1], 3);
    input.grid[0][1] = -1;
    input.grid[1][0] = -1;
    input.grid[16][15] = -3;
    input.grid[15][16] = 500;
    input.visible_enemies[0] = {1, 1};
    input.num_visible_npcs = 3;
    for (int i = 0; i < 3; ++i) {
        input.visible_npcs[i].id = -(i + 1);
        input.visible_npcs[i].pos = {15, 16};
    }
    input.my_units_gold[1] = 1000;
    input.snapshot_valid = 1;
    input.snapshot.window_begin = 0;
    input.snapshot.window_end = 4;
    for (int i = 0; i < REGION_COUNT; ++i) {
        input.snapshot.regions[i] = {i + 1, 1, 1, 10, 5, 5, 1};
    }
    checkOutput(moveDecision(&input));

    auto concentrated = baseInput(2);
    reveal(concentrated, concentrated.my_units[0], 5);
    reveal(concentrated, concentrated.my_units[1], 2);
    concentrated.grid[4][0] = 500;
    GameOutput concentrated_output = moveDecision(&concentrated);
    checkOutput(concentrated_output);
#ifndef STRATEGY_FAST
    assert(concentrated_output.k >= 4);
#else
    assert(concentrated_output.k == 3 && concentrated_output.vp == 0);
#endif

    auto trapped = baseInput(1);
    reveal(trapped, trapped.my_units[0], 2);
    reveal(trapped, trapped.my_units[1], 2);
    trapped.grid[0][1] = trapped.grid[1][0] = -1;
    trapped.grid[16][15] = trapped.grid[15][16] = -1;
    GameOutput trapped_output = moveDecision(&trapped);
    checkOutput(trapped_output);
    assert(std::all_of(std::begin(trapped_output.actions), std::end(trapped_output.actions),
                       [](int action) { return action == 4; }));

    auto reset = baseInput(0);
    reveal(reset, reset.my_units[0], 2);
    reveal(reset, reset.my_units[1], 2);
    GameOutput reset_output = moveDecision(&reset);
    checkOutput(reset_output);
#ifndef STRATEGY_FAST
    assert(reset_output.vp == 1);
#endif

    regressionCases();
}

void fuzz() {
    std::mt19937 rng(20260812);
    auto input = baseInput(0);
    input.my_units[0] = {0, 0};
    input.my_units[1] = {16, 16};
    for (int round = 0; round < 500; ++round) {
        input.round = round;
        for (int row = 0; row < GRID_SIZE; ++row) {
            for (int col = 0; col < GRID_SIZE; ++col) {
                unsigned value = rng() % 100;
                input.grid[row][col] = value < 70 ? -5 : value < 75 ? -1
                                           : value < 80 ? -3 : value < 92 ? 0
                                           : static_cast<int>(rng() % 500 + 1);
            }
        }
        reveal(input, input.my_units[0], 2);
        reveal(input, input.my_units[1], 2);
        input.grid[input.my_units[0].row][input.my_units[0].col] = 0;
        input.grid[input.my_units[1].row][input.my_units[1].col] = 0;
        input.my_units_gold[0] = rng() % 5000;
        input.my_units_gold[1] = rng() % 5000;
        input.gold_opp = rng() % 10000;
        input.visible_enemies[0] = (rng() % 2) ? Position{8, 8} : Position{-1, -1};
        input.visible_enemies[1] = {-1, -1};
        input.num_visible_npcs = rng() % (MAX_NPCS + 1);
        for (int i = 0; i < input.num_visible_npcs; ++i) {
            input.visible_npcs[i].id = -(i + 1);
            input.visible_npcs[i].pos = {static_cast<int>(rng() % 17), static_cast<int>(rng() % 17)};
        }
        input.snapshot_valid = round % 5 == 0;
        checkOutput(moveDecision(&input));
    }
}

void benchmark() {
    constexpr int iterations = 100000;
    auto input = baseInput(0);
    input.my_units[0] = {7, 7};
    input.my_units[1] = {9, 9};
    reveal(input, input.my_units[0], 3);
    reveal(input, input.my_units[1], 3);
    input.grid[7][8] = 40;
    input.grid[8][7] = 25;
    input.grid[9][8] = 80;
    input.grid[8][9] = -3;
    for (int i = 0; i < 1000; ++i) {
        input.round = i % 500;
        checkOutput(moveDecision(&input));
    }
    std::vector<int64_t> samples;
    samples.reserve(iterations);
    volatile int checksum = 0;
    for (int i = 0; i < iterations; ++i) {
        input.round = i % 500;
        auto before = std::chrono::steady_clock::now();
        GameOutput output = moveDecision(&input);
        auto after = std::chrono::steady_clock::now();
        checksum = checksum + output.actions[i % S] + output.k;
        samples.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(after - before).count());
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "benchmark calls=" << iterations
              << " median_ns=" << samples[iterations / 2]
              << " p90_ns=" << samples[iterations * 9 / 10]
              << " max_ns=" << samples.back()
              << " checksum=" << checksum << '\n';
}

}  // namespace

int main() {
    edgeCases();
    fuzz();
    benchmark();
    std::cout << "all tests passed\n";
}
