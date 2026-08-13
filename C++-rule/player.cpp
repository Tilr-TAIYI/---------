#include "game_api.h"

#include <cstdint>
#include <cstring>
#include <limits>

namespace {

constexpr int N = GRID_SIZE;
constexpr int CELLS = N * N;
constexpr int UNKNOWN = -5;
constexpr int BOMB = -3;
constexpr int WALL = -1;
constexpr int STAY = 4;
constexpr int DR[4] = {-1, 1, 0, 0};
constexpr int DC[4] = {0, 0, -1, 1};
constexpr int INF_SCORE = 1000000000;

constexpr const char* MAPS[3][N] = {
    {
        "00010000000001000", "00000000000000000", "01100000000000110",
        "10010000000001001", "00001000000010000", "00000100000100000",
        "00010000000001000", "00000001010000000", "00001010001010000",
        "00000001010000000", "00010000000001000", "00000100000100000",
        "00001000000010000", "10010000000001001", "01100000000000110",
        "00000000000000000", "00010000000001000",
    },
    {
        "00000000000000000", "00000000000000000", "00100010001000100",
        "00000000000000000", "00001000100010000", "00000000000000000",
        "00100010001000100", "00000000000000000", "00001000000010000",
        "00000000000000000", "00100010001000100", "00000000000000000",
        "00001000100010000", "00000000000000000", "00100010001000100",
        "00000000000000000", "00000000000000000",
    },
    {
        "00000000000000000", "00000000000000000", "00111000000011100",
        "00111000000011100", "00001111011110000", "00001111011110000",
        "00001111011110000", "00000000000000000", "00001110001110000",
        "00000000000000000", "00001111011110000", "00001111011110000",
        "00001111011110000", "00111000000011100", "00111000000011100",
        "00000000000000000", "00000000000000000",
    },
};

inline bool inside(int row, int col) {
    return static_cast<unsigned>(row) < N && static_cast<unsigned>(col) < N;
}

inline int cellId(int row, int col) {
    return row * N + col;
}

inline bool validPosition(Position pos) {
    return inside(pos.row, pos.col);
}

struct Runtime {
    uint8_t distances[3][CELLS][CELLS];
    int8_t terrain[N][N];       // -1 unknown, 0 passable, 1 wall
    int16_t content[N][N];      // most recently observed grid value
    int16_t last_seen[N][N];
    Position last_enemy[2];
    int16_t enemy_seen[2];
    Position last_npc[MAX_NPCS];
    int16_t npc_seen[MAX_NPCS];
    int candidate_maps;
    int map_id;
    int last_round;
    bool bought_vision;

    Runtime() {
        buildDistances();
        reset();
    }

    void buildDistances() {
        for (int map = 0; map < 3; ++map) {
            for (int source = 0; source < CELLS; ++source) {
                std::memset(distances[map][source], 0xff, CELLS);
                int sr = source / N;
                int sc = source % N;
                if (MAPS[map][sr][sc] == '1') {
                    continue;
                }
                int queue[CELLS];
                int head = 0;
                int tail = 0;
                queue[tail++] = source;
                distances[map][source][source] = 0;
                while (head < tail) {
                    int current = queue[head++];
                    int row = current / N;
                    int col = current % N;
                    for (int action = 0; action < 4; ++action) {
                        int nr = row + DR[action];
                        int nc = col + DC[action];
                        if (!inside(nr, nc) || MAPS[map][nr][nc] == '1') {
                            continue;
                        }
                        int next = cellId(nr, nc);
                        if (distances[map][source][next] == 0xff) {
                            distances[map][source][next] =
                                static_cast<uint8_t>(distances[map][source][current] + 1);
                            queue[tail++] = next;
                        }
                    }
                }
            }
        }
    }

    void reset() {
        std::memset(terrain, -1, sizeof(terrain));
        std::memset(content, 0, sizeof(content));
        for (int row = 0; row < N; ++row) {
            for (int col = 0; col < N; ++col) {
                last_seen[row][col] = -1;
            }
        }
        for (int i = 0; i < 2; ++i) {
            last_enemy[i] = {-1, -1};
            enemy_seen[i] = -1;
        }
        for (int i = 0; i < MAX_NPCS; ++i) {
            last_npc[i] = {-1, -1};
            npc_seen[i] = -1;
        }
        candidate_maps = 0x7;
        map_id = 0;
        last_round = -1;
        bought_vision = false;
    }

    void observe(const GameInput& input) {
        if (input.round == 0 || input.round < last_round) {
            reset();
        }
        last_round = input.round;
        int survivors = candidate_maps;
        int observed_cells = 0;
        for (int row = 0; row < N; ++row) {
            for (int col = 0; col < N; ++col) {
                int value = input.grid[row][col];
                if (value == UNKNOWN) {
                    continue;
                }
                ++observed_cells;
                terrain[row][col] = value == WALL ? 1 : 0;
                content[row][col] = static_cast<int16_t>(value);
                last_seen[row][col] = static_cast<int16_t>(input.round);
                for (int map = 0; map < 3; ++map) {
                    if ((survivors & (1 << map)) != 0
                            && ((value == WALL) != (MAPS[map][row][col] == '1'))) {
                        survivors &= ~(1 << map);
                    }
                }
            }
        }
        candidate_maps = survivors;
        // A template is authoritative only after the complete terrain has been observed.
        map_id = observed_cells == CELLS
               ? (survivors == 1) ? 1 : (survivors == 2) ? 2 : (survivors == 4) ? 3 : 0
               : 0;

        for (int i = 0; i < 2; ++i) {
            if (validPosition(input.visible_enemies[i])) {
                last_enemy[i] = input.visible_enemies[i];
                enemy_seen[i] = static_cast<int16_t>(input.round);
            }
        }
        int count = input.num_visible_npcs;
        if (count < 0) count = 0;
        if (count > MAX_NPCS) count = MAX_NPCS;
        for (int i = 0; i < count; ++i) {
            int id = -input.visible_npcs[i].id;
            if (id >= 1 && id <= MAX_NPCS && validPosition(input.visible_npcs[i].pos)) {
                last_npc[id - 1] = input.visible_npcs[i].pos;
                npc_seen[id - 1] = static_cast<int16_t>(input.round);
            }
        }
    }

    bool wallAt(int row, int col) const {
        if (!inside(row, col)) return true;
        if (terrain[row][col] >= 0) return terrain[row][col] == 1;
        return false;
    }

    int distance(Position from, Position to) const {
        if (!validPosition(from) || !validPosition(to)) return 99;
        if (map_id != 0) {
            uint8_t value = distances[map_id - 1][cellId(from.row, from.col)][cellId(to.row, to.col)];
            return value == 0xff ? 99 : value;
        }
        // A partial template match is not authoritative: fog may hide a different map.
        // Observed walls constrain moves; unknown terrain gets an optimistic Manhattan estimate.
        int dr = from.row - to.row;
        int dc = from.col - to.col;
        return (dr < 0 ? -dr : dr) + (dc < 0 ? -dc : dc);
    }
};

Runtime runtime;

struct JointResult {
    Position positions[2];
    int collisions;
    bool executed[2][S];
};

JointResult simulateJoint(const GameInput& input, const int* actions[2],
                          const int lengths[2], int order) {
    JointResult result{{input.my_units[0], input.my_units[1]}, 0, {}};
    for (int phase = 0; phase < 2; ++phase) {
        int unit = phase == 0 ? order : 1 - order;
        for (int step = 0; step < lengths[unit]; ++step) {
            int action = actions[unit][step];
            if (action == STAY) continue;
            Position next = {result.positions[unit].row + DR[action],
                             result.positions[unit].col + DC[action]};
            if (runtime.wallAt(next.row, next.col)
                    || (next.row == result.positions[1 - unit].row
                        && next.col == result.positions[1 - unit].col)) {
                ++result.collisions;
            } else {
                result.positions[unit] = next;
                result.executed[unit][step] = true;
            }
        }
    }
    return result;
}

void legalizeJoint(const GameInput& input, int* actions[2], const int lengths[2], int order) {
    Position positions[2] = {input.my_units[0], input.my_units[1]};
    for (int phase = 0; phase < 2; ++phase) {
        int unit = phase == 0 ? order : 1 - order;
        for (int step = 0; step < lengths[unit]; ++step) {
            int action = actions[unit][step];
            if (action == STAY) continue;
            Position next = {positions[unit].row + DR[action], positions[unit].col + DC[action]};
            if (runtime.wallAt(next.row, next.col)
                    || (next.row == positions[1 - unit].row
                        && next.col == positions[1 - unit].col)) {
                actions[unit][step] = STAY;
            } else {
                positions[unit] = next;
            }
        }
    }
}

int npcCountAt(int row, int col, int round) {
    int count = 0;
    for (int i = 0; i < MAX_NPCS; ++i) {
        if (runtime.npc_seen[i] == round
                && runtime.last_npc[i].row == row && runtime.last_npc[i].col == col) {
            ++count;
        }
    }
    return count;
}

bool enemyAt(int row, int col, const GameInput& input) {
    for (int i = 0; i < 2; ++i) {
        if (input.visible_enemies[i].row == row && input.visible_enemies[i].col == col) {
            return true;
        }
    }
    return false;
}

int nearestEnemyDistance(Position pos, const GameInput& input) {
    int best = 99;
    bool visible = false;
    for (int i = 0; i < 2; ++i) {
        if (validPosition(input.visible_enemies[i])) {
            visible = true;
            int value = runtime.distance(pos, input.visible_enemies[i]);
            if (value < best) best = value;
        }
    }
    if (!visible) {
        for (int i = 0; i < 2; ++i) {
            int age = input.round - runtime.enemy_seen[i];
            if (age >= 1 && age <= 2 && validPosition(runtime.last_enemy[i])) {
                int value = runtime.distance(pos, runtime.last_enemy[i]) - age * 3;
                if (value < 0) value = 0;
                if (value < best) best = value;
            }
        }
    }
    return best;
}

int centerBias(int row, int col) {
    int dr = row - 8;
    int dc = col - 8;
    if (dr < 0) dr = -dr;
    if (dc < 0) dc = -dc;
    int chebyshev = dr > dc ? dr : dc;
    if (chebyshev <= 4) return 13 - chebyshev;
    return 3 - chebyshev;
}

int territoryBias(int unit, int row, int col, const GameInput& input) {
    Position start = input.my_units[unit];
    bool top = start.row <= 8;
    bool left = start.col <= 8;
    int anchor_row = top ? 6 : 10;
    int anchor_col = left ? 6 : 10;
    int distance = (row > anchor_row ? row - anchor_row : anchor_row - row)
                 + (col > anchor_col ? col - anchor_col : anchor_col - col);
    return 7 - distance;
}

#ifndef STRATEGY_FAST
int regionAt(int row, int col) {
    if (row >= 4 && row <= 12 && col >= 4 && col <= 12) return 1;
    if (row <= 3 && col <= 12) return 2;
    if (col <= 3 && row >= 4) return 3;
    if (row >= 13 && col >= 4) return 4;
    return 5;
}

int snapshotBias(int row, int col, const GameInput& input) {
    if (input.snapshot_valid != 1) return 0;
    int id = regionAt(row, col);
    for (int i = 0; i < REGION_COUNT; ++i) {
        const RegionStat& stat = input.snapshot.regions[i];
        if (stat.id != id) continue;
        int uncollected = stat.gold_generated - stat.gold_collected;
        if (uncollected < 0) uncollected = 0;
        int score = stat.gold_remaining / 8 + uncollected / 20 - stat.occupants * 3;
        if (score > 20) score = 20;
        return score;
    }
    return 0;
}
#endif

int visibleGoldValue(int row, int col, const GameInput& input) {
    int value = input.grid[row][col];
    if (value >= 1) return value;
    if (value == UNKNOWN && runtime.content[row][col] >= 1) {
        int age = input.round - runtime.last_seen[row][col];
        if (age <= 2) return runtime.content[row][col] / (age + 1);
    }
    return 0;
}

#ifndef STRATEGY_FAST
struct Candidate {
    int actions[S];
    int length;
    Position end;
    int score;
    int step_base_score[S];
    int step_cell[S];
    int gold_score[S];
    int gold_multiplier[S];
    int bomb_multiplier[S];
    bool npc_risk[S];
    uint64_t visited[5];
};

struct SearchContext {
    const GameInput* input;
    int unit;
    int length;
    Position peer;
    Candidate top[10];
    int top_count;
    int path[S];
    int gold[N][N];
    int region_bias[N][N];
    bool protect_lead;
};

void insertCandidate(SearchContext& context, const Candidate& candidate) {
    int position = context.top_count;
    if (position < 10) {
        ++context.top_count;
    } else if (candidate.score <= context.top[9].score) {
        return;
    } else {
        position = 9;
    }
    while (position > 0 && context.top[position - 1].score < candidate.score) {
        if (position < 10) context.top[position] = context.top[position - 1];
        --position;
    }
    context.top[position] = candidate;
}

void markVisited(Candidate& candidate, int id) {
    candidate.visited[id >> 6] |= uint64_t{1} << (id & 63);
}

void enumeratePaths(SearchContext& context, int depth, Position pos, int score,
                    int carried, Candidate candidate) {
    if (depth == context.length) {
        candidate.length = context.length;
        candidate.end = pos;
        candidate.score = score + territoryBias(context.unit, pos.row, pos.col, *context.input);
        for (int i = 0; i < context.length; ++i) candidate.actions[i] = context.path[i];
        for (int i = context.length; i < S; ++i) candidate.actions[i] = STAY;
        insertCandidate(context, candidate);
        return;
    }

    bool moved = false;
    for (int action = 0; action < 4; ++action) {
        int row = pos.row + DR[action];
        int col = pos.col + DC[action];
        if (runtime.wallAt(row, col)
                || enemyAt(row, col, *context.input)) {
            continue;
        }
        moved = true;
        int base_delta = centerBias(row, col) + context.region_bias[row][col];
        int delta = base_delta;
        int id = cellId(row, col);
        bool already = (candidate.visited[id >> 6] & (uint64_t{1} << (id & 63))) != 0;
        int& gold = context.gold[row][col];
        int taken = 0;
        int multiplier = (!already && nearestEnemyDistance({row, col}, *context.input) <= depth + 1)
                       ? 91 : 115;
        if (gold > 0) {
            taken = (65 * gold + 99) / 100;
            if (taken > gold) taken = gold;
            gold -= taken;
            delta += taken * multiplier;
        }
        int value = context.input->grid[row][col];
        int bomb_multiplier = 0;
        if (value == BOMB || (value == UNKNOWN && runtime.content[row][col] == BOMB
                              && context.input->round - runtime.last_seen[row][col] <= 10)) {
            bomb_multiplier = context.protect_lead ? 75 : 55;
            delta -= 180 + carried * bomb_multiplier;
        }
        int npcs = npcCountAt(row, col, context.input->round);
        bool npc_risk = npcs >= 3;
        if (npc_risk) delta -= 80 + (carried + taken) * 7;
        if (runtime.last_seen[row][col] < 0) base_delta += context.protect_lead ? 2 : 22;
        else {
            int age = context.input->round - runtime.last_seen[row][col];
            if (age > 8) base_delta += age > 30 ? 13 : 7;
        }
        if (already) base_delta -= 4;
        delta += base_delta - (centerBias(row, col) + context.region_bias[row][col]);

        context.path[depth] = action;
        candidate.step_base_score[depth] = base_delta;
        candidate.step_cell[depth] = id;
        candidate.gold_score[depth] = taken * multiplier;
        candidate.gold_multiplier[depth] = multiplier;
        candidate.bomb_multiplier[depth] = bomb_multiplier;
        candidate.npc_risk[depth] = npc_risk;
        markVisited(candidate, id);
        enumeratePaths(context, depth + 1, {row, col}, score + delta,
                       carried + taken, candidate);
        if (gold >= 0) gold += taken;
        // Unmarking is safe only when this cell was first visited on this branch.
        if (!already) {
            candidate.visited[id >> 6] &= ~(uint64_t{1} << (id & 63));
        }
    }
    if (!moved) {
        context.path[depth] = STAY;
        candidate.step_base_score[depth] = -2;
        candidate.step_cell[depth] = -1;
        candidate.gold_score[depth] = 0;
        candidate.gold_multiplier[depth] = 0;
        candidate.bomb_multiplier[depth] = 0;
        candidate.npc_risk[depth] = false;
        enumeratePaths(context, depth + 1, pos, score - 2, carried, candidate);
    }
}

void buildCandidates(SearchContext& context) {
    context.top_count = 0;
    for (int row = 0; row < N; ++row) {
        for (int col = 0; col < N; ++col) {
            context.gold[row][col] = visibleGoldValue(row, col, *context.input);
            context.region_bias[row][col] = snapshotBias(row, col, *context.input);
        }
    }
    Candidate initial{};
    if (validPosition(context.input->my_units[context.unit])) {
        enumeratePaths(context, 0, context.input->my_units[context.unit], 0,
                       context.input->my_units_gold[context.unit], initial);
    }
    if (context.top_count == 0) {
        Candidate fallback{};
        fallback.length = context.length;
        fallback.end = context.input->my_units[context.unit];
        fallback.score = -INF_SCORE / 2;
        for (int i = 0; i < S; ++i) fallback.actions[i] = STAY;
        context.top[0] = fallback;
        context.top_count = 1;
    }
}

int overlapPenalty(const Candidate& left, const Candidate& right) {
    int penalty = 0;
    if (left.end.row == right.end.row && left.end.col == right.end.col) penalty += 50000;
    for (int word = 0; word < 5; ++word) {
        uint64_t overlap = left.visited[word] & right.visited[word];
        while (overlap) {
            overlap &= overlap - 1;
            penalty += 22;
        }
    }
    int distance = runtime.distance(left.end, right.end);
    if (distance <= 1) penalty += 16;
    return penalty;
}

int jointScore(const Candidate& left, const Candidate& right,
               const GameInput& input, int order) {
    const int* actions[2] = {left.actions, right.actions};
    const int lengths[2] = {left.length, right.length};
    const Candidate* candidates[2] = {&left, &right};
    JointResult result = simulateJoint(input, actions, lengths, order);
    if (result.collisions != 0) return -INF_SCORE / 2;
    int touched_ids[S];
    int remaining_gold[S];
    int touched_count = 0;
    int score = 0;
    int carried[2] = {input.my_units_gold[0], input.my_units_gold[1]};
    for (int phase = 0; phase < 2; ++phase) {
        int unit = phase == 0 ? order : 1 - order;
        const Candidate& candidate = *candidates[unit];
        for (int step = 0; step < lengths[unit]; ++step) {
            score += candidate.step_base_score[step];
            int id = candidate.step_cell[step];
            if (id < 0) continue;
            int gold_index = 0;
            while (gold_index < touched_count && touched_ids[gold_index] != id) ++gold_index;
            if (gold_index == touched_count) {
                touched_ids[touched_count] = id;
                remaining_gold[touched_count] = visibleGoldValue(id / N, id % N, input);
                ++touched_count;
            }
            int taken = 0;
            if (remaining_gold[gold_index] > 0) {
                taken = (65 * remaining_gold[gold_index] + 99) / 100;
                if (taken > remaining_gold[gold_index]) taken = remaining_gold[gold_index];
                remaining_gold[gold_index] -= taken;
                score += taken * candidate.gold_multiplier[step];
            }
            if (candidate.bomb_multiplier[step] != 0) {
                score -= 180 + carried[unit] * candidate.bomb_multiplier[step];
            }
            if (candidate.npc_risk[step]) {
                score -= 80 + (carried[unit] + taken) * 7;
            }
            carried[unit] += taken;
        }
        score += territoryBias(unit, result.positions[unit].row,
                               result.positions[unit].col, input);
    }
    if (result.positions[0].row == result.positions[1].row
            && result.positions[0].col == result.positions[1].col) score -= 50000;
    return score;
}

GameOutput balancedDecision(const GameInput& input) {
    GameOutput output{};
    for (int i = 0; i < S; ++i) output.actions[i] = STAY;
    output.k = 3;
    output.order = 0;
    output.vp = 0;

    if (!validPosition(input.my_units[0]) || !validPosition(input.my_units[1])) return output;

    int best_score = -INF_SCORE;
    Candidate best_left{};
    Candidate best_right{};
    int best_k = 3;
    int best_order = 0;
    int nearby_gold[2] = {0, 0};
    for (int unit = 0; unit < 2; ++unit) {
        Position pos = input.my_units[unit];
        for (int row = 0; row < N; ++row) {
            for (int col = 0; col < N; ++col) {
                int value = visibleGoldValue(row, col, input);
                if (value > 0 && runtime.distance(pos, {row, col}) <= 5) nearby_gold[unit] += value;
            }
        }
    }
    int k_begin = nearby_gold[1] > nearby_gold[0] * 3 + 30 ? 1 : 2;
    int k_end = nearby_gold[0] > nearby_gold[1] * 3 + 30 ? 5 : 4;
    for (int k = k_begin; k <= k_end; ++k) {
        SearchContext left{};
        left.input = &input;
        left.unit = 0;
        left.length = k;
        left.peer = input.my_units[1];
        left.protect_lead = input.round >= 450
                         && input.my_units_gold[0] + input.my_units_gold[1] > input.gold_opp;
        buildCandidates(left);

        SearchContext right{};
        right.input = &input;
        right.unit = 1;
        right.length = S - k;
        right.peer = input.my_units[0];
        right.protect_lead = left.protect_lead;
        buildCandidates(right);

        for (int i = 0; i < left.top_count; ++i) {
            for (int j = 0; j < right.top_count; ++j) {
                int shared_penalty = overlapPenalty(left.top[i], right.top[j]);
                int score_order_0 = jointScore(left.top[i], right.top[j], input, 0) - shared_penalty
                                  + (left.top[i].score >= right.top[j].score ? 4 : 0);
                int score_order_1 = jointScore(left.top[i], right.top[j], input, 1) - shared_penalty
                                  + (right.top[j].score > left.top[i].score ? 4 : 0);
                int order = score_order_1 > score_order_0 ? 1 : 0;
                int score = order == 0 ? score_order_0 : score_order_1;
                if (score > best_score) {
                    best_score = score;
                    best_left = left.top[i];
                    best_right = right.top[j];
                    best_k = k;
                    best_order = order;
                }
            }
        }
    }

    output.k = best_k;
    output.order = best_order;
    for (int i = 0; i < best_k; ++i) output.actions[i] = best_left.actions[i];
    for (int i = 0; i < S - best_k; ++i) output.actions[best_k + i] = best_right.actions[i];
    int* selected_actions[2] = {output.actions, output.actions + best_k};
    const int selected_lengths[2] = {best_k, S - best_k};
    legalizeJoint(input, selected_actions, selected_lengths, output.order);

    if (!runtime.bought_vision && input.round < 450) {
        int unseen = 0;
        for (int unit = 0; unit < 2; ++unit) {
            Position pos = input.my_units[unit];
            for (int dr = -3; dr <= 3; ++dr) {
                for (int dc = -3; dc <= 3; ++dc) {
                    int row = pos.row + dr;
                    int col = pos.col + dc;
                    if (inside(row, col) && (dr < -2 || dr > 2 || dc < -2 || dc > 2)
                            && input.grid[row][col] == UNKNOWN) {
                        ++unseen;
                    }
                }
            }
        }
        if (unseen >= 8) {
            output.vp = 1;
            runtime.bought_vision = true;
        }
    }
    return output;
}
#endif

#ifdef STRATEGY_FAST
int fastStepScore(int unit, Position pos, int action, int depth, int gold,
                   const GameInput& input, Position peer) {
    int row = pos.row + DR[action];
    int col = pos.col + DC[action];
    (void)peer;
    if (runtime.wallAt(row, col) || enemyAt(row, col, input)) return -INF_SCORE;
    int score = centerBias(row, col) * 3 + territoryBias(unit, row, col, input);
    int value = visibleGoldValue(row, col, input);
    if (value > 0) score += ((65 * value + 99) / 100) * 120;
    if (input.grid[row][col] == BOMB) score -= 220 + gold * 35;
    if (npcCountAt(row, col, input.round) >= 3) score -= 100 + gold * 4;
    if (runtime.last_seen[row][col] < 0) score += 20;
    else if (input.round - runtime.last_seen[row][col] > 10) score += 8;
    int enemy_distance = nearestEnemyDistance({row, col}, input);
    if (value > 0 && enemy_distance <= depth + 1) score -= value * 12;
    return score;
}

GameOutput fastDecision(const GameInput& input) {
    GameOutput output{};
    output.k = 3;
    output.order = 0;
    output.vp = 0;
    int unit_score[2] = {0, 0};
    for (int unit = 0; unit < 2; ++unit) {
        Position pos = input.my_units[unit];
        Position peer = input.my_units[1 - unit];
        for (int depth = 0; depth < 3; ++depth) {
            int best_action = STAY;
            int best_score = -INF_SCORE;
            for (int action = 0; action < 4; ++action) {
                int score = fastStepScore(unit, pos, action, depth,
                                          input.my_units_gold[unit], input, peer);
                if (score > best_score) {
                    best_score = score;
                    best_action = action;
                }
            }
            output.actions[unit * 3 + depth] = best_action;
            if (best_action != STAY) {
                pos.row += DR[best_action];
                pos.col += DC[best_action];
            }
            unit_score[unit] += best_score == -INF_SCORE ? -1000 : best_score;
        }
    }
    const int* actions[2] = {output.actions, output.actions + 3};
    const int lengths[2] = {3, 3};
    JointResult order0 = simulateJoint(input, actions, lengths, 0);
    JointResult order1 = simulateJoint(input, actions, lengths, 1);

    int score0_units[2] = {0, 0};
    int score1_units[2] = {0, 0};
    const JointResult* results[2] = {&order0, &order1};
    int* scores[2] = {score0_units, score1_units};
    for (int choice = 0; choice < 2; ++choice) {
        for (int unit = 0; unit < 2; ++unit) {
            Position pos = input.my_units[unit];
            for (int step = 0; step < 3; ++step) {
                int action = actions[unit][step];
                if (!results[choice]->executed[unit][step]) continue;
                scores[choice][unit] += fastStepScore(unit, pos, action, step,
                                                       input.my_units_gold[unit], input, pos);
                pos.row += DR[action];
                pos.col += DC[action];
            }
        }
    }
    int score0 = score0_units[0] + score0_units[1] - order0.collisions * 220
               + (score0_units[0] >= score0_units[1] ? 4 : 0);
    int score1 = score1_units[0] + score1_units[1] - order1.collisions * 220
               + (score1_units[1] > score1_units[0] ? 4 : 0);
    output.order = score1 > score0 ? 1 : 0;
    int* selected_actions[2] = {output.actions, output.actions + 3};
    legalizeJoint(input, selected_actions, lengths, output.order);
    return output;
}
#endif

}  // namespace

#if defined(__GNUC__)
#define GOLDRUSH_EXPORT __attribute__((visibility("default")))
#else
#define GOLDRUSH_EXPORT __declspec(dllexport)
#endif

extern "C" GOLDRUSH_EXPORT GameOutput moveDecision(const GameInput* input) {
    GameOutput fallback{};
    for (int i = 0; i < S; ++i) fallback.actions[i] = STAY;
    fallback.k = 3;
    fallback.order = 0;
    fallback.vp = 0;
    if (input == nullptr || input->round < 0) return fallback;
    runtime.observe(*input);
#ifdef STRATEGY_FAST
    return fastDecision(*input);
#else
    return balancedDecision(*input);
#endif
}
