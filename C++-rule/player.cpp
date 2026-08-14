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
    int known_cells;
    int map_id;
    int last_round;
    bool bought_vision;
    Position spawn[2];
    Position recent_positions[2][8];
    uint8_t recent_count[2];
    uint8_t recent_next[2];
    int last_target[2];
    int stagnant_rounds[2];
    int previous_gold[2];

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
            spawn[i] = {-1, -1};
            recent_count[i] = 0;
            recent_next[i] = 0;
            last_target[i] = -1;
            stagnant_rounds[i] = 0;
            previous_gold[i] = 0;
            for (Position& position : recent_positions[i]) {
                position = {-1, -1};
            }
        }
        for (int i = 0; i < MAX_NPCS; ++i) {
            last_npc[i] = {-1, -1};
            npc_seen[i] = -1;
        }
        candidate_maps = 0x7;
        known_cells = 0;
        map_id = 0;
        last_round = -1;
        bought_vision = false;
    }

    void observe(const GameInput& input) {
        if (input.round == 0 || input.round < last_round) {
            reset();
        }
        last_round = input.round;
        for (int unit = 0; unit < 2; ++unit) {
            if (input.round == 0 && !validPosition(spawn[unit])) {
                spawn[unit] = input.my_units[unit];
            }
            if (validPosition(input.my_units[unit])) {
                if (recent_count[unit] != 0) {
                    int previous_index = (recent_next[unit] + 7) & 7;
                    Position previous = recent_positions[unit][previous_index];
                    if (previous.row == input.my_units[unit].row
                            && previous.col == input.my_units[unit].col
                            && input.my_units_gold[unit] <= previous_gold[unit]) {
                        ++stagnant_rounds[unit];
                    } else {
                        stagnant_rounds[unit] = 0;
                    }
                }
                recent_positions[unit][recent_next[unit]] = input.my_units[unit];
                recent_next[unit] = static_cast<uint8_t>((recent_next[unit] + 1) & 7);
                if (recent_count[unit] < 8) ++recent_count[unit];
                previous_gold[unit] = input.my_units_gold[unit];
            }
        }
        int survivors = candidate_maps;
        for (int row = 0; row < N; ++row) {
            for (int col = 0; col < N; ++col) {
                int value = input.grid[row][col];
                if (value == UNKNOWN) {
                    continue;
                }
                if (terrain[row][col] < 0) {
                    ++known_cells;
                }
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
        map_id = known_cells == CELLS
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

#ifndef STRATEGY_FAST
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
#endif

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

#ifndef STRATEGY_FAST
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
constexpr int FAST_TARGETS = 8;
constexpr uint8_t UNREACHABLE = 0xff;

enum class TargetType : uint8_t { Gold, Frontier, Region, Hold };

struct Target {
    uint16_t cell;
    TargetType type;
    int base;
    uint8_t unknown_view;
    uint8_t region;
};

struct DistanceField {
    uint8_t value[CELLS];
};

struct Route {
    int actions[S];
    Position positions[S + 1];
    int prefix_score[S + 1];
    int cells[S];
    uint8_t flags[S];
    uint8_t npc_count[S];
    uint8_t unknown_final[S + 1];
    uint8_t recent_final[S + 1];
    int progress[S + 1];
    int reverse_prefix[S + 1];
    int stay_prefix[S + 1];
};

struct FastPlan {
    int score;
    int pickup;
    int non_stay;
    int target_index[2];
    int k;
    int order;
    bool valid;
};

int fastRegionAt(int row, int col) {
    if (row >= 4 && row <= 12 && col >= 4 && col <= 12) return 1;
    if (row <= 3 && col <= 12) return 2;
    if (col <= 3 && row >= 4) return 3;
    if (row >= 13 && col >= 4) return 4;
    return 5;
}

int unknownView(Position center) {
    int count = 0;
    for (int row = center.row - 2; row <= center.row + 2; ++row) {
        for (int col = center.col - 2; col <= center.col + 2; ++col) {
            count += inside(row, col) && runtime.terrain[row][col] < 0;
        }
    }
    return count;
}

bool sameCell(Position left, Position right) {
    return left.row == right.row && left.col == right.col;
}

int positionDistance(Position left, Position right) {
    int dr = left.row - right.row;
    int dc = left.col - right.col;
    return (dr < 0 ? -dr : dr) + (dc < 0 ? -dc : dc);
}

void insertFastTarget(Target targets[FAST_TARGETS], int& count, Target candidate,
                      int reserved) {
    for (int index = 0; index < count; ++index) {
        if (targets[index].cell == candidate.cell && targets[index].type == candidate.type) return;
    }
    if (count < reserved) {
        targets[count++] = candidate;
        return;
    }
    int worst = 0;
    for (int index = 1; index < count; ++index) {
        if (targets[index].base < targets[worst].base) worst = index;
    }
    if (candidate.base > targets[worst].base) targets[worst] = candidate;
}

int buildTargets(const GameInput& input, Target targets[FAST_TARGETS]) {
    int count = 0;
    for (int row = 0; row < N; ++row) {
        for (int col = 0; col < N; ++col) {
            int value = visibleGoldValue(row, col, input);
            if (value <= 0) continue;
            Position position{row, col};
            int distance = runtime.distance(input.my_units[0], position);
            int other_distance = runtime.distance(input.my_units[1], position);
            if (other_distance < distance) distance = other_distance;
            int pickup = (65 * value + 99) / 100;
            Target target{static_cast<uint16_t>(cellId(row, col)), TargetType::Gold,
                          pickup * 16 - distance * 5,
                          static_cast<uint8_t>(unknownView(position)),
                          static_cast<uint8_t>(fastRegionAt(row, col))};
            insertFastTarget(targets, count, target, 4);
        }
    }

    for (int unit = 0; unit < 2 && count < 6; ++unit) {
        int best_cell = -1;
        int best_score = -INF_SCORE;
        int best_unknown = 0;
        for (int row = 0; row < N; ++row) {
            for (int col = 0; col < N; ++col) {
                if (runtime.terrain[row][col] != 0) continue;
                Position position{row, col};
                int unseen = unknownView(position);
                if (unseen == 0) continue;
                if (count > 0 && targets[count - 1].type == TargetType::Frontier) {
                    Position first{targets[count - 1].cell / N, targets[count - 1].cell % N};
                    if (positionDistance(position, first) < 5) continue;
                }
                int distance = runtime.distance(input.my_units[unit], position);
                int score = unseen * 18 - distance * 3;
                if (score > best_score || (score == best_score && cellId(row, col) < best_cell)) {
                    best_score = score;
                    best_cell = cellId(row, col);
                    best_unknown = unseen;
                }
            }
        }
        if (best_cell >= 0) {
            targets[count++] = {static_cast<uint16_t>(best_cell), TargetType::Frontier,
                                best_score, static_cast<uint8_t>(best_unknown),
                                static_cast<uint8_t>(fastRegionAt(best_cell / N, best_cell % N))};
        }
    }

    int region_cell = -1;
    int region_base = -INF_SCORE;
    int region_id = 0;
    if (input.snapshot_valid == 1) {
        for (int index = 0; index < REGION_COUNT; ++index) {
            const RegionStat& stat = input.snapshot.regions[index];
            int remaining = stat.gold_remaining + stat.gold_generated - stat.gold_collected;
            int score = remaining - stat.occupants * 4;
            if (score > region_base) {
                region_base = score;
                region_id = stat.id;
            }
        }
    }
    const Position ring[4] = {{4, 4}, {4, 12}, {12, 12}, {12, 4}};
    Position preferred = ring[(input.round >> 3) & 3];
    for (int row = 0; row < N; ++row) {
        for (int col = 0; col < N; ++col) {
            if (runtime.wallAt(row, col)) continue;
            if (region_id != 0 && fastRegionAt(row, col) != region_id) continue;
            int distance = positionDistance({row, col}, preferred);
            if (region_cell < 0 || distance < positionDistance({region_cell / N, region_cell % N}, preferred)) {
                region_cell = cellId(row, col);
            }
        }
    }
    if (count < FAST_TARGETS - 1 && region_cell >= 0) {
        targets[count++] = {static_cast<uint16_t>(region_cell), TargetType::Region,
                            region_base == -INF_SCORE ? 4 : region_base / 8,
                            static_cast<uint8_t>(unknownView({region_cell / N, region_cell % N})),
                            static_cast<uint8_t>(fastRegionAt(region_cell / N, region_cell % N))};
    }
    targets[count++] = {0xffff, TargetType::Hold, 0, 0, 0};
    return count;
}

void buildDistanceField(const Target& target, DistanceField& field) {
    std::memset(field.value, 0xff, sizeof(field.value));
    if (target.type == TargetType::Hold) return;
    int queue[CELLS];
    int head = 0;
    int tail = 0;
    queue[tail++] = target.cell;
    field.value[target.cell] = 0;
    while (head < tail) {
        int current = queue[head++];
        int row = current / N;
        int col = current % N;
        for (int action = 0; action < 4; ++action) {
            int next_row = row + DR[action];
            int next_col = col + DC[action];
            if (runtime.wallAt(next_row, next_col)) continue;
            int next = cellId(next_row, next_col);
            if (field.value[next] != UNREACHABLE) continue;
            field.value[next] = static_cast<uint8_t>(field.value[current] + 1);
            queue[tail++] = next;
        }
    }
}

int recentEndpointPenalty(int unit, Position position) {
    int penalty = 0;
    for (int index = 0; index < runtime.recent_count[unit]; ++index) {
        if (sameCell(runtime.recent_positions[unit][index], position)) penalty += 3;
    }
    return penalty;
}

int safeContinuation(Position position, int previous_action, int unit,
                     const GameInput& input) {
    int best_action = STAY;
    int best_score = -INF_SCORE;
    for (int action = 0; action < 4; ++action) {
        Position next{position.row + DR[action], position.col + DC[action]};
        if (runtime.wallAt(next.row, next.col) || enemyAt(next.row, next.col, input)) continue;
        int score = unknownView(next) * 12 - recentEndpointPenalty(unit, next) * 5;
        if (previous_action == action) score += 7;
        if (previous_action != STAY && (action ^ 1) == previous_action) score -= 9;
        if (score > best_score) {
            best_score = score;
            best_action = action;
        }
    }
    return best_action;
}

void buildRoute(int unit, const Target& target, const DistanceField& field,
                const GameInput& input, Route& route) {
    route.positions[0] = input.my_units[unit];
    route.prefix_score[0] = 0;
    route.unknown_final[0] = static_cast<uint8_t>(unknownView(route.positions[0]));
    route.recent_final[0] = static_cast<uint8_t>(recentEndpointPenalty(unit, route.positions[0]));
    route.progress[0] = 0;
    route.reverse_prefix[0] = 0;
    route.stay_prefix[0] = 0;
    int previous_action = STAY;
    int gold_entries = 0;
    bool target_reached = target.type == TargetType::Hold;
    for (int depth = 0; depth < S; ++depth) {
        Position position = route.positions[depth];
        int action = STAY;
        int current = cellId(position.row, position.col);
        uint8_t current_distance = field.value[current];
        if (target.type != TargetType::Hold && !target_reached && current_distance != 0) {
            for (int candidate = 0; candidate < 4; ++candidate) {
                Position next{position.row + DR[candidate], position.col + DC[candidate]};
                if (runtime.wallAt(next.row, next.col) || enemyAt(next.row, next.col, input)) continue;
                uint8_t next_distance = field.value[cellId(next.row, next.col)];
                if (next_distance == UNREACHABLE || next_distance >= current_distance) continue;
                int candidate_score = -recentEndpointPenalty(unit, next) * 4;
                if (previous_action == candidate) candidate_score += 2;
                if (action == STAY || candidate_score > route.prefix_score[depth + 1]) {
                    action = candidate;
                    route.prefix_score[depth + 1] = candidate_score;
                }
            }
        } else if (target.type == TargetType::Gold && gold_entries < 2) {
            if (current == target.cell) {
                if (gold_entries == 0) gold_entries = 1;
                if (gold_entries == 1 && depth + 1 < S) {
                    action = safeContinuation(position, previous_action, unit, input);
                }
            } else {
                for (int candidate = 0; candidate < 4; ++candidate) {
                    Position next{position.row + DR[candidate], position.col + DC[candidate]};
                    if (cellId(next.row, next.col) == target.cell) {
                        action = candidate;
                        gold_entries = 2;
                        break;
                    }
                }
            }
        } else if (target.type == TargetType::Frontier || target.type == TargetType::Region) {
            action = safeContinuation(position, previous_action, unit, input);
        }
        Position next = position;
        if (action != STAY) {
            next.row += DR[action];
            next.col += DC[action];
            if (runtime.wallAt(next.row, next.col) || enemyAt(next.row, next.col, input)) {
                action = STAY;
                next = position;
            }
        }
        if (target.type != TargetType::Hold && cellId(next.row, next.col) == target.cell) {
            target_reached = true;
            if (target.type == TargetType::Gold && action != STAY) ++gold_entries;
        }
        route.actions[depth] = action;
        route.positions[depth + 1] = next;
        route.prefix_score[depth + 1] = route.prefix_score[depth] + (action != STAY);
        route.cells[depth] = cellId(next.row, next.col);
        route.flags[depth] = static_cast<uint8_t>((action != STAY ? 1 : 0)
                           | (input.grid[next.row][next.col] == BOMB ? 2 : 0));
        route.npc_count[depth] = static_cast<uint8_t>(npcCountAt(next.row, next.col, input.round));
        route.unknown_final[depth + 1] = static_cast<uint8_t>(unknownView(next));
        route.recent_final[depth + 1] = static_cast<uint8_t>(recentEndpointPenalty(unit, next));
        uint8_t start_distance = target.type == TargetType::Hold
                               ? UNREACHABLE : field.value[cellId(route.positions[0].row,
                                                                 route.positions[0].col)];
        uint8_t end_distance = target.type == TargetType::Hold
                             ? UNREACHABLE : field.value[cellId(next.row, next.col)];
        route.progress[depth + 1] = start_distance == UNREACHABLE || end_distance == UNREACHABLE
                                  ? 0 : static_cast<int>(start_distance) - end_distance;
        route.reverse_prefix[depth + 1] = route.reverse_prefix[depth]
                                        + (action != STAY && previous_action != STAY
                                           && (action ^ 1) == previous_action);
        route.stay_prefix[depth + 1] = route.stay_prefix[depth] + (action == STAY);
        previous_action = action;
    }
}

int viewOverlap(Position left, Position right) {
    int row_begin = left.row - 2 > right.row - 2 ? left.row - 2 : right.row - 2;
    int row_end = left.row + 2 < right.row + 2 ? left.row + 2 : right.row + 2;
    int col_begin = left.col - 2 > right.col - 2 ? left.col - 2 : right.col - 2;
    int col_end = left.col + 2 < right.col + 2 ? left.col + 2 : right.col + 2;
    int result = 0;
    for (int row = row_begin; row <= row_end; ++row) {
        for (int col = col_begin; col <= col_end; ++col) {
            result += inside(row, col) && runtime.terrain[row][col] < 0;
        }
    }
    return result;
}

bool wasRecentEndpoint(int unit, Position position, int turns_back) {
    if (runtime.recent_count[unit] <= turns_back) return false;
    int index = (runtime.recent_next[unit] + 7 - turns_back) & 7;
    return sameCell(runtime.recent_positions[unit][index], position);
}

FastPlan evaluateFastPlan(const GameInput& input, const Target targets[FAST_TARGETS],
                          const DistanceField fields[FAST_TARGETS],
                          const Route routes[2][FAST_TARGETS], int left_target,
                          int right_target, int k, int order) {
    FastPlan plan{-INF_SCORE, 0, 0, {left_target, right_target}, k, order, false};
    Position positions[2] = {input.my_units[0], input.my_units[1]};
    int carried[2] = {input.my_units_gold[0], input.my_units_gold[1]};
    int touched_ids[S];
    int residual_gold[S];
    int touched_count = 0;
    int triggered_bombs[S];
    int bomb_count = 0;
    int loss = 0;
    int lengths[2] = {k, S - k};
    int selected[2] = {left_target, right_target};

    for (int phase = 0; phase < 2; ++phase) {
        int unit = phase == 0 ? order : 1 - order;
        const Route& route = routes[unit][selected[unit]];
        for (int step = 0; step < lengths[unit]; ++step) {
            int action = route.actions[step];
            if (action == STAY) {
                continue;
            }
            Position next{positions[unit].row + DR[action], positions[unit].col + DC[action]};
            if (runtime.wallAt(next.row, next.col) || enemyAt(next.row, next.col, input)
                    || sameCell(next, positions[1 - unit])) return plan;
            positions[unit] = next;
            ++plan.non_stay;
            int id = route.cells[step];
            int gold_index = 0;
            while (gold_index < touched_count && touched_ids[gold_index] != id) ++gold_index;
            if (gold_index == touched_count) {
                touched_ids[touched_count] = id;
                residual_gold[touched_count] = visibleGoldValue(next.row, next.col, input);
                ++touched_count;
            }
            if (residual_gold[gold_index] > 0) {
                int taken = (65 * residual_gold[gold_index] + 99) / 100;
                if (taken > residual_gold[gold_index]) taken = residual_gold[gold_index];
                residual_gold[gold_index] -= taken;
                carried[unit] += taken;
                plan.pickup += taken;
            }
            bool bomb = (route.flags[step] & 2) != 0;
            if (bomb) {
                int bomb_index = 0;
                while (bomb_index < bomb_count && triggered_bombs[bomb_index] != id) ++bomb_index;
                if (bomb_index == bomb_count) {
                    triggered_bombs[bomb_count++] = id;
                    int burned = (carried[unit] + 9) / 10;
                    carried[unit] -= burned;
                    loss += burned;
                }
            }
            if (route.npc_count[step] >= 3) {
                int trampled = (carried[unit] + 19) / 20;
                carried[unit] -= trampled;
                loss += trampled;
            }
        }
    }

    (void)fields;
    const Route& left_route = routes[0][left_target];
    const Route& right_route = routes[1][right_target];
    int progress[2] = {left_route.progress[k], right_route.progress[S - k]};
    int overlap = viewOverlap(positions[0], positions[1]);
    int new_view = left_route.unknown_final[k] + right_route.unknown_final[S - k] - overlap;
    int exploration_factor = 1 + (runtime.stagnant_rounds[0] > runtime.stagnant_rounds[1]
                                ? runtime.stagnant_rounds[0] : runtime.stagnant_rounds[1]);
    if (exploration_factor > 4) exploration_factor = 4;
    plan.score = (plan.pickup - loss) * 64 + (progress[0] + progress[1]) * 10
               + new_view * exploration_factor * 3 - overlap * 2;
    if (targets[left_target].type == TargetType::Region) plan.score += targets[left_target].base;
    if (targets[right_target].type == TargetType::Region) plan.score += targets[right_target].base;
    if (left_target == right_target && targets[left_target].type != TargetType::Gold
            && targets[left_target].type != TargetType::Hold) plan.score -= 45;
    if (positionDistance(positions[0], positions[1]) <= 1) plan.score -= 12;
    if (plan.pickup == 0 && new_view == 0 && progress[0] + progress[1] <= 0) {
        int reverse_count = left_route.reverse_prefix[k] + right_route.reverse_prefix[S - k];
        int stay_count = left_route.stay_prefix[k] + right_route.stay_prefix[S - k];
        plan.score -= reverse_count * 28 + stay_count * 4;
        if (wasRecentEndpoint(0, positions[0], 2)) plan.score -= 90;
        if (wasRecentEndpoint(1, positions[1], 2)) plan.score -= 90;
        plan.score -= left_route.recent_final[k] * 8;
        plan.score -= right_route.recent_final[S - k] * 8;
    }
    plan.valid = true;
    return plan;
}

bool betterFastPlan(const FastPlan& candidate, const FastPlan& best) {
    if (!candidate.valid) return false;
    if (!best.valid || candidate.score != best.score) return candidate.score > best.score;
    if (candidate.pickup != best.pickup) return candidate.pickup > best.pickup;
    if (candidate.non_stay != best.non_stay) return candidate.non_stay > best.non_stay;
    return false;
}

GameOutput fastDecision(const GameInput& input) {
    GameOutput output{};
    for (int& action : output.actions) action = STAY;
    output.k = 0;
    output.order = 1;
    output.vp = 0;
    if (!validPosition(input.my_units[0]) || !validPosition(input.my_units[1])) return output;

    Target targets[FAST_TARGETS]{};
    int target_count = buildTargets(input, targets);
    DistanceField fields[FAST_TARGETS];
    Route routes[2][FAST_TARGETS]{};
    for (int target = 0; target < target_count; ++target) {
        buildDistanceField(targets[target], fields[target]);
        for (int unit = 0; unit < 2; ++unit) {
            buildRoute(unit, targets[target], fields[target], input, routes[unit][target]);
        }
    }

    FastPlan best{-INF_SCORE, 0, 0, {-1, -1}, 0, 1, false};
    for (int left_target = 0; left_target < target_count; ++left_target) {
        for (int right_target = 0; right_target < target_count; ++right_target) {
            for (int k = 0; k <= S; ++k) {
                int order_begin = k == S ? 0 : k == 0 ? 1 : 0;
                int order_end = k == 0 || k == S ? order_begin + 1 : 2;
                for (int order = order_begin; order < order_end; ++order) {
                    FastPlan candidate = evaluateFastPlan(input, targets, fields, routes,
                                                          left_target, right_target, k, order);
                    if (betterFastPlan(candidate, best)) best = candidate;
                }
            }
        }
    }
    if (!best.valid) return output;

    output.k = best.k;
    output.order = best.order;
    for (int step = 0; step < best.k; ++step) {
        output.actions[step] = routes[0][best.target_index[0]].actions[step];
    }
    for (int step = 0; step < S - best.k; ++step) {
        output.actions[best.k + step] = routes[1][best.target_index[1]].actions[step];
    }
    for (int unit = 0; unit < 2; ++unit) {
        const Target& target = targets[best.target_index[unit]];
        runtime.last_target[unit] = target.type == TargetType::Hold ? -1 : target.cell;
    }
    return output;
}
#endif

}  // namespace

#ifdef GOLDRUSH_TESTING
#if defined(__GNUC__)
#define GOLDRUSH_TEST_EXPORT __attribute__((visibility("default")))
#else
#define GOLDRUSH_TEST_EXPORT __declspec(dllexport)
#endif
extern "C" GOLDRUSH_TEST_EXPORT int goldrushTestMapId() {
    return runtime.map_id;
}
#endif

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
