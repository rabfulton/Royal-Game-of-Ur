#include "ai.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <sstream>
#include <vector>

namespace ur::ai {

namespace {

// Positional value of occupying square s (1..14) in Finkel's Royal Game of Ur.
// Note: squares 4 and 14 do NOT carry a permanent "stay-on-rosette" bonus because
// extra rolls are only earned on landing; staying on 4 or 14 blocks trailing pieces.
constexpr std::array<double, 15> kFinkelSquareVal = {
    0.0,  // 0: reserve
    3.5,  // 1: private start
    6.0,  // 2: prime staging for rosette 4 (6/16)
    7.5,  // 3: private start
    9.5,  // 4: first rosette (safe)
    11.5, // 5: shared entry
    14.5, // 6: prime staging for central rosette 8 (6/16)
    17.0, // 7: shared
    22.5, // 8: central protected rosette (base value; dynamic blockade added below)
    23.5, // 9: shared
    26.5, // 10: shared
    29.5, // 11: shared
    33.5, // 12: prime staging for exit/rosette 14
    43.5, // 13: safe exit lane (exits on 2 = 6/16)
    45.0, // 14: safe exit rosette (only exits on 1 = 4/16)
};

// Positional value of occupying square s (1..16) in Masters' Royal Game of Ur.
// Rolls 1 and 2 are equally common (3/8 each), rolls 3 and 4 are 1/8 each,
// rosettes fall every 4th square (4, 8, 12, 16), and no shared square is safe.
constexpr std::array<double, 17> kMastersSquareVal = {
    0.0,  // 0: reserve
    3.0,  // 1: private start
    5.5,  // 2: 2 behind rosette 4 (3/8)
    7.5,  // 3: 1 behind rosette 4 (3/8)
    9.5,  // 4: rosette 1 (private)
    11.5, // 5: shared center entry
    14.5, // 6: 2 behind rosette 8 (3/8)
    17.0, // 7: 1 behind rosette 8 (3/8)
    19.5, // 8: rosette 2 (unsafe)
    22.0, // 9: shared bridge
    25.0, // 10: 2 behind rosette 12 (3/8)
    28.0, // 11: 1 behind rosette 12 (3/8)
    31.0, // 12: rosette 3 (head-to-head with opp 16)
    34.5, // 13: head-to-head with opp 15 (exits on 4 = 1/8)
    38.0, // 14: far end center (exits on 3 = 1/8, 2 behind rosette 16)
    42.0, // 15: 1 behind rosette 16 (exits on 2 = 3/8)
    46.5, // 16: final rosette (exits on 1 = 3/8, vulnerable to opp 8..11)
};

constexpr double kEvalScale = 58.0;
constexpr double kEvalCap = 0.95; // Terminal wins are +-1.0, strictly outside non-terminal range.

constexpr std::array<double, 5> roll_probabilities(const Ruleset &r) noexcept
{
    if (r.dice_count == 3 && r.zero_rolls_four) {
        return {0.0, 3.0 / 8.0, 3.0 / 8.0, 1.0 / 8.0, 1.0 / 8.0};
    }
    return {1.0 / 16.0, 4.0 / 16.0, 6.0 / 16.0, 4.0 / 16.0, 1.0 / 16.0};
}

struct FastRules {
    int pieces{7};
    int route_len{14};
    int exit_step{15};
    int shared_first{5};
    int shared_last{12};
    int safe_rosette{8};
    bool extra_roll{true};
    bool is_masters{false};
    std::array<int, 4> rosettes{4, 8, 14, 0};
    std::array<int, 17> opp_step_map{};
    std::uint32_t shared_mask{0};
    std::uint32_t rosette_mask{0};
    std::uint32_t safe_mask{0};
    std::uint32_t before_safe_mask{0};
    std::uint32_t start_lane_mask{0};

    int num_rolls{5};
    std::array<double, 5> roll_prob{};
    std::array<int, 5> roll_order{};
    std::array<double, 5> prob_after{};

    explicit FastRules(const Ruleset &r) noexcept
        : pieces(r.pieces_per_player)
        , route_len(r.route_length)
        , exit_step(r.exit_step())
        , shared_first(r.shared_first_step)
        , shared_last(r.shared_last_step)
        , safe_rosette(r.safe_rosette_step)
        , extra_roll(r.rosette_grants_extra_roll)
        , is_masters(r.route_length == 16 && r.zero_rolls_four)
        , rosettes(r.rosette_steps)
        , roll_prob(roll_probabilities(r))
    {
        for (int s = 1; s <= route_len && s <= 16; ++s) {
            const int opp_s = r.opponent_step(s);
            opp_step_map[static_cast<std::size_t>(s)] = opp_s;
            if (opp_s > 0)
                shared_mask |= (1u << s);
        }
        for (int s : rosettes) {
            if (s >= 1 && s <= route_len)
                rosette_mask |= (1u << s);
        }
        if (safe_rosette >= 1 && safe_rosette <= route_len) {
            safe_mask = (1u << safe_rosette);
            for (int s = 1; s < safe_rosette; ++s)
                before_safe_mask |= (1u << s);
        }
        for (int s = 1; s < shared_first - 1; ++s)
            start_lane_mask |= (1u << s);

        if (r.dice_count == 3 && r.zero_rolls_four) {
            num_rolls = 4;
            roll_order = {1, 2, 3, 4, 0};
            prob_after = {5.0 / 8.0, 2.0 / 8.0, 1.0 / 8.0, 0.0, 0.0};
        } else {
            num_rolls = 5;
            roll_order = {2, 1, 3, 4, 0};
            prob_after = {10.0 / 16.0, 6.0 / 16.0, 2.0 / 16.0, 1.0 / 16.0, 0.0};
        }
    }
};

struct FastState {
    std::uint32_t board[2]{0, 0};
    std::uint8_t reserve[2]{7, 7};
    std::uint8_t finished[2]{0, 0};
    std::uint8_t active{1}; // 0 = upper, 1 = lower
};

FastState to_fast(const Position &pos) noexcept
{
    FastState s;
    s.board[0] = pos.board[0];
    s.board[1] = pos.board[1];
    s.reserve[0] = static_cast<std::uint8_t>(pos.reserve[0]);
    s.reserve[1] = static_cast<std::uint8_t>(pos.reserve[1]);
    s.finished[0] = static_cast<std::uint8_t>(pos.finished[0]);
    s.finished[1] = static_cast<std::uint8_t>(pos.finished[1]);
    s.active = static_cast<std::uint8_t>(side_index(pos.active_side));
    return s;
}

// Lossless 45-bit canonical key for a chance-node FastState (16 bits per board + counts + side).
inline std::uint64_t pack_key(const FastState &s) noexcept
{
    std::uint64_t k = static_cast<std::uint64_t>((s.board[0] >> 1) & 0xFFFFu);
    k |= static_cast<std::uint64_t>((s.board[1] >> 1) & 0xFFFFu) << 16;
    k |= static_cast<std::uint64_t>(s.reserve[0] & 0x7u) << 32;
    k |= static_cast<std::uint64_t>(s.reserve[1] & 0x7u) << 35;
    k |= static_cast<std::uint64_t>(s.finished[0] & 0x7u) << 38;
    k |= static_cast<std::uint64_t>(s.finished[1] & 0x7u) << 41;
    k |= static_cast<std::uint64_t>(s.active & 1u) << 44;
    return k;
}

inline std::uint64_t mix_hash(std::uint64_t k) noexcept
{
    k ^= k >> 30;
    k *= 0xbf58476d1ce4e5b9ull;
    k ^= k >> 27;
    k *= 0x94d049bb133111ebull;
    k ^= k >> 31;
    return k;
}

// Probability that `attacker` captures a defender sitting on defender's `defender_step` next roll.
double single_roll_capture_prob_fast(std::uint32_t attacker_board, int defender_step,
                                     const FastRules &r) noexcept
{
    const std::uint32_t bit = 1u << defender_step;
    if ((r.shared_mask & bit) == 0 || (r.safe_mask & bit) != 0)
        return 0.0;
    const int atk_target = r.opp_step_map[static_cast<std::size_t>(defender_step)];
    double prob = 0.0;
    for (int d = 1; d <= 4; ++d) {
        const int origin = atk_target - d;
        if (origin >= 1 && (attacker_board & (1u << origin)) != 0)
            prob += r.roll_prob[static_cast<std::size_t>(d)];
    }
    return prob;
}

double single_roll_capture_prob(const Position &pos, Side attacker, int defender_step,
                                const Ruleset &rules) noexcept
{
    const int atk_target = rules.opponent_step(defender_step);
    if (atk_target == 0 || rules.is_safe_rosette(defender_step))
        return 0.0;
    const auto probs = roll_probabilities(rules);
    double prob = 0.0;
    for (int d = 1; d <= 4; ++d) {
        const int origin = atk_target - d;
        if (origin >= 1 && pos.has_piece(attacker, origin))
            prob += probs[static_cast<std::size_t>(d)];
    }
    return prob;
}

int likeliest_capture_roll(const Position &pos, Side attacker, int defender_step,
                           const Ruleset &rules) noexcept
{
    const int atk_target = rules.opponent_step(defender_step);
    if (atk_target == 0 || rules.is_safe_rosette(defender_step))
        return 0;
    const auto probs = roll_probabilities(rules);
    int best_d = 0;
    double best_p = 0.0;
    for (int d = 1; d <= 4; ++d) {
        const int origin = atk_target - d;
        if (origin >= 1 && pos.has_piece(attacker, origin) && probs[static_cast<std::size_t>(d)] > best_p) {
            best_p = probs[static_cast<std::size_t>(d)];
            best_d = d;
        }
    }
    return best_d;
}

inline double square_base_value(int step, const FastRules &r) noexcept
{
    if (r.route_len == 14 && step >= 1 && step <= 14)
        return kFinkelSquareVal[static_cast<std::size_t>(step)];
    if (r.route_len == 16 && step >= 1 && step <= 16)
        return kMastersSquareVal[static_cast<std::size_t>(step)];
    double v = static_cast<double>(step) * 2.5;
    if (step > r.shared_last)
        v += 10.0;
    return v;
}

// Raw unbounded strategic evaluation for one side in `s`.
double side_raw_score(const FastState &s, int me, const FastRules &r) noexcept
{
    const int opp = me ^ 1;
    const std::uint32_t my_b = s.board[me];
    const std::uint32_t opp_b = s.board[opp];
    const bool my_turn = (s.active == me);

    double score = static_cast<double>(s.finished[me]) * 62.0;

    // Count opponent counters still behind the central safe rosette (Finkel).
    const int opp_behind_safe = (r.safe_mask != 0)
        ? (static_cast<int>(s.reserve[opp]) + std::popcount(opp_b & r.before_safe_mask))
        : 0;

    // Safe waiting-move counters (reserve + steps 1..3) prevent zugzwang.
    const int waiting_moves = static_cast<int>(s.reserve[me])
        + std::popcount(my_b & r.start_lane_mask);

    // Walk set bits on my board.
    std::uint32_t bits = my_b;
    while (bits != 0) {
        const int step = std::countr_zero(bits);
        bits &= (bits - 1);
        const std::uint32_t bit = 1u << step;

        const double sq_val = square_base_value(step, r);
        score += sq_val;

        if ((bit & r.safe_mask) != 0) {
            // Central safe rosette is huge while opponent still has pieces behind it,
            // but becomes a race obstacle once all opponent pieces have passed it.
            if (opp_behind_safe > 0) {
                score += 4.2 * static_cast<double>(std::min(opp_behind_safe, 4));
                if (waiting_moves == 0)
                    score -= 6.5; // Zugzwang: forced off square 8 on bad rolls.
                else if (waiting_moves == 1)
                    score -= 1.5;
            }
        } else if ((bit & r.shared_mask) != 0) {
            // Vulnerable shared square: turn-aware capture risk proportional to lost progress.
            const double risk = single_roll_capture_prob_fast(opp_b, step, r);
            if (risk > 0.0) {
                const double loss_cost = sq_val + 4.5;
                const double turn_scale = my_turn ? 0.48 : 1.15;
                score -= risk * loss_cost * turn_scale;
            }
        }
    }

    // Congestion penalties for camping on non-safe rosettes while blocking trailing pieces.
    if (r.route_len == 14) {
        if ((my_b & (1u << 4)) != 0 && waiting_moves > 0)
            score -= 1.8;
        if ((my_b & (1u << 14)) != 0) {
            // Square 14 only exits on a 1 (25%) and blocks 12/13 from landing on 14.
            if ((my_b & (1u << 13)) != 0)
                score -= 5.0;
            if ((my_b & (1u << 12)) != 0)
                score -= 2.5;
            // Late-game stranded piece on 14 with few alternative moves.
            if (static_cast<int>(s.finished[me]) >= r.pieces - 2)
                score -= 2.5;
        }
    } else if (r.is_masters) {
        if ((my_b & (1u << 4)) != 0 && waiting_moves > 0)
            score -= 1.8;
    }

    // Empty-rosette staging potential: probability of landing on an empty rosette next roll.
    const double rosette_turn_scale = my_turn ? 1.20 : 0.85;
    for (int ros : r.rosettes) {
        if (ros < 1 || ros > r.route_len)
            continue;
        const std::uint32_t rbit = 1u << ros;
        if ((my_b & rbit) != 0)
            continue;
        if ((rbit & r.safe_mask) != 0 && (opp_b & rbit) != 0)
            continue;

        double hit_p = 0.0;
        for (int d = 1; d <= 4; ++d) {
            const int orig = ros - d;
            if (orig == 0) {
                if (s.reserve[me] > 0)
                    hit_p += r.roll_prob[static_cast<std::size_t>(d)];
            } else if (orig >= 1 && (my_b & (1u << orig)) != 0) {
                hit_p += r.roll_prob[static_cast<std::size_t>(d)];
            }
        }
        if (hit_p > 0.0) {
            double weight = r.is_masters ? 6.2 : 5.0;
            if ((rbit & r.safe_mask) != 0)
                weight = opp_behind_safe > 0 ? 11.5 : 4.5;
            else if (ros == r.route_len)
                weight = r.is_masters ? 7.0 : 5.5;
            score += hit_p * weight * rosette_turn_scale;
        }
    }

    // Offensive initiative when it is our turn and we threaten vulnerable opponent pieces.
    if (my_turn) {
        std::uint32_t opp_shared = opp_b & r.shared_mask & ~r.safe_mask;
        while (opp_shared != 0) {
            const int step = std::countr_zero(opp_shared);
            opp_shared &= (opp_shared - 1);
            const double threat = single_roll_capture_prob_fast(my_b, step, r);
            if (threat > 0.0)
                score += threat * (square_base_value(step, r) + 4.5) * 0.28;
        }
        score += 4.5; // Tempo bonus for holding the roll.
    }

    return score;
}

inline double eval_raw_diff(const FastState &s, int root, const FastRules &r) noexcept
{
    return side_raw_score(s, root, r) - side_raw_score(s, root ^ 1, r);
}

// Bounded win-probability-like evaluation in (-kEvalCap, +kEvalCap).
// Concavity of tanh naturally encourages safe racing when ahead and variance/captures when behind.
inline double eval_bounded(const FastState &s, int root, const FastRules &r) noexcept
{
    if (s.finished[root] >= r.pieces)
        return 1.0;
    if (s.finished[root ^ 1] >= r.pieces)
        return -1.0;
    return kEvalCap * std::tanh(eval_raw_diff(s, root, r) / kEvalScale);
}

struct FastMove {
    std::uint8_t from; // 0 = reserve, 1..14 = step
    std::uint8_t to;   // 1..14 = step, 15 = exit
    std::int16_t order;
};

// Generate and order all legal moves for `s.active` given `roll` (1..4) without heap allocation.
int generate_ordered_moves(const FastState &s, int roll, const FastRules &r,
                           std::array<FastMove, 8> &out) noexcept
{
    const int me = s.active;
    const int opp = me ^ 1;
    const std::uint32_t my_b = s.board[me];
    const std::uint32_t opp_b = s.board[opp];
    const std::uint32_t blocked = my_b | (opp_b & r.safe_mask);
    int count = 0;

    auto push_move = [&](int from, int to) {
        std::int16_t prio = static_cast<std::int16_t>(to);
        if (to == r.exit_step) {
            prio = (s.finished[me] + 1 >= r.pieces) ? 2000 : 260;
        } else {
            const std::uint32_t to_bit = 1u << to;
            const int opp_to = r.opp_step_map[static_cast<std::size_t>(to)];
            const bool cap = opp_to > 0 && (opp_b & (1u << opp_to)) != 0;
            if ((to_bit & r.safe_mask) != 0)
                prio = 500;
            else if (cap && (to_bit & r.rosette_mask) != 0)
                prio = static_cast<std::int16_t>(460 + opp_to * 10);
            else if (cap)
                prio = static_cast<std::int16_t>(320 + opp_to * 10);
            else if ((to_bit & r.rosette_mask) != 0)
                prio = 240;
            else if (from <= r.shared_last && to > r.shared_last)
                prio = 210;
            else if (from >= r.shared_first && from <= r.shared_last && from != r.safe_rosette)
                prio = static_cast<std::int16_t>(120 + to);
        }
        out[static_cast<std::size_t>(count++)] = {
            static_cast<std::uint8_t>(from),
            static_cast<std::uint8_t>(to),
            prio,
        };
    };

    if (s.reserve[me] > 0) {
        const int to = roll;
        if (to <= r.route_len && (blocked & (1u << to)) == 0)
            push_move(0, to);
    }

    std::uint32_t bits = my_b;
    while (bits != 0) {
        const int from = std::countr_zero(bits);
        bits &= (bits - 1);
        const int to = from + roll;
        if (to > r.exit_step)
            continue;
        if (to == r.exit_step) {
            push_move(from, to);
        } else if ((blocked & (1u << to)) == 0) {
            push_move(from, to);
        }
    }

    // Insertion sort (at most 7 moves).
    for (int i = 1; i < count; ++i) {
        const FastMove key = out[static_cast<std::size_t>(i)];
        int j = i - 1;
        while (j >= 0 && out[static_cast<std::size_t>(j)].order < key.order) {
            out[static_cast<std::size_t>(j + 1)] = out[static_cast<std::size_t>(j)];
            --j;
        }
        out[static_cast<std::size_t>(j + 1)] = key;
    }
    return count;
}

inline FastState apply_fast_move(const FastState &s, int from, int to, const FastRules &r) noexcept
{
    FastState next = s;
    const int me = s.active;
    const int opp = me ^ 1;

    if (from == 0)
        --next.reserve[me];
    else
        next.board[me] &= ~(1u << from);

    if (to == r.exit_step) {
        ++next.finished[me];
        next.active = static_cast<std::uint8_t>(opp);
        return next;
    }

    const std::uint32_t to_bit = 1u << to;
    const int opp_to = r.opp_step_map[static_cast<std::size_t>(to)];
    if (opp_to > 0 && (next.board[opp] & (1u << opp_to)) != 0) {
        next.board[opp] &= ~(1u << opp_to);
        ++next.reserve[opp];
    }
    next.board[me] |= to_bit;
    if (!(r.extra_roll && (to_bit & r.rosette_mask) != 0))
        next.active = static_cast<std::uint8_t>(opp);
    return next;
}

struct TTEntry {
    std::uint64_t key{0}; // 45-bit exact state key + 1 bit valid (bit 63)
    float lower{-1.0f};
    float upper{1.0f};
    std::uint8_t depth{0};
};

class FastExpectiminimax {
public:
    FastExpectiminimax(int root, const FastRules &rules,
                       std::chrono::steady_clock::time_point deadline,
                       std::size_t tt_bits)
        : m_root(root)
        , m_rules(rules)
        , m_deadline(deadline)
        , m_mask((std::size_t{1} << tt_bits) - 1)
        , m_tt(std::size_t{1} << tt_bits)
    {}

    std::uint64_t nodes() const noexcept { return m_nodes; }
    bool timed_out() const noexcept { return m_timed_out; }

    // Exact Star1 Alpha-Beta Expectiminimax over chance nodes with values strictly in [-1, +1].
    double search_chance(const FastState &s, int depth, double alpha, double beta) noexcept
    {
        ++m_nodes;
        if ((m_nodes & 4095u) == 0 && std::chrono::steady_clock::now() >= m_deadline) {
            m_timed_out = true;
            return eval_bounded(s, m_root, m_rules);
        }

        if (s.finished[m_root] >= m_rules.pieces)
            return 1.0;
        if (s.finished[m_root ^ 1] >= m_rules.pieces)
            return -1.0;
        if (depth <= 0)
            return eval_bounded(s, m_root, m_rules);

        const std::uint64_t state_key = pack_key(s) | (1ull << 63);
        const std::size_t slot = static_cast<std::size_t>(mix_hash(state_key)) & m_mask;
        TTEntry &entry = m_tt[slot];
        if (entry.key == state_key && entry.depth >= depth) {
            if (static_cast<double>(entry.lower) >= beta)
                return static_cast<double>(entry.lower);
            if (static_cast<double>(entry.upper) <= alpha)
                return static_cast<double>(entry.upper);
            if (entry.lower == entry.upper)
                return static_cast<double>(entry.lower);
            alpha = std::max(alpha, static_cast<double>(entry.lower));
            beta = std::min(beta, static_cast<double>(entry.upper));
        }

        const double orig_alpha = alpha;
        const double orig_beta = beta;
        double sum = 0.0;

        for (int i = 0; i < m_rules.num_rolls; ++i) {
            const int roll = m_rules.roll_order[static_cast<std::size_t>(i)];
            const double p = m_rules.roll_prob[static_cast<std::size_t>(roll)];
            const double p_after = m_rules.prob_after[static_cast<std::size_t>(i)];

            // Exact Star1 sub-window for this chance branch.
            const double a_i = std::max(-1.0, (alpha - sum - p_after) / p);
            const double b_i = std::min(1.0, (beta - sum + p_after) / p);

            double val = 0.0;
            if (roll == 0) {
                FastState passed = s;
                passed.active ^= 1;
                val = search_chance(passed, depth - 1, a_i, b_i);
            } else {
                val = search_decision(s, roll, depth, a_i, b_i);
            }
            if (m_timed_out)
                return sum + p * val;

            sum += p * val;

            // Exact fail-high / fail-low Star1 cutoffs.
            const double max_possible = sum + p_after;
            const double min_possible = sum - p_after;
            if (min_possible >= beta) {
                store_tt(entry, state_key, depth, min_possible, 1.0);
                return min_possible;
            }
            if (max_possible <= alpha) {
                store_tt(entry, state_key, depth, -1.0, max_possible);
                return max_possible;
            }
        }

        // Exact value (or bound relative to original window).
        const double lo = (sum > orig_alpha) ? sum : -1.0;
        const double hi = (sum < orig_beta) ? sum : 1.0;
        store_tt(entry, state_key, depth, lo, hi);
        return sum;
    }

    double search_decision(const FastState &s, int roll, int depth, double alpha, double beta) noexcept
    {
        ++m_nodes;
        std::array<FastMove, 8> moves;
        const int count = generate_ordered_moves(s, roll, m_rules, moves);
        if (count == 0) {
            FastState passed = s;
            passed.active ^= 1;
            return search_chance(passed, depth - 1, alpha, beta);
        }

        const bool maximizing = (s.active == m_root);
        if (maximizing) {
            double best = -1.0;
            for (int i = 0; i < count; ++i) {
                const FastState next = apply_fast_move(s, moves[static_cast<std::size_t>(i)].from,
                                                       moves[static_cast<std::size_t>(i)].to, m_rules);
                const double val = search_chance(next, depth - 1, alpha, beta);
                if (m_timed_out)
                    return best;
                if (val > best)
                    best = val;
                if (best > alpha)
                    alpha = best;
                if (alpha >= beta)
                    break;
            }
            return best;
        }

        double best = 1.0;
        for (int i = 0; i < count; ++i) {
            const FastState next = apply_fast_move(s, moves[static_cast<std::size_t>(i)].from,
                                                   moves[static_cast<std::size_t>(i)].to, m_rules);
            const double val = search_chance(next, depth - 1, alpha, beta);
            if (m_timed_out)
                return best;
            if (val < best)
                best = val;
            if (best < beta)
                beta = best;
            if (alpha >= beta)
                break;
        }
        return best;
    }

private:
    static void store_tt(TTEntry &entry, std::uint64_t key, int depth, double lo, double hi) noexcept
    {
        if (entry.key == key && entry.depth == depth) {
            entry.lower = std::max(entry.lower, static_cast<float>(lo));
            entry.upper = std::min(entry.upper, static_cast<float>(hi));
            if (entry.lower > entry.upper)
                entry.lower = entry.upper = static_cast<float>(0.5 * (lo + hi));
        } else if (depth >= entry.depth || entry.key != key) {
            entry.key = key;
            entry.depth = static_cast<std::uint8_t>(depth);
            entry.lower = static_cast<float>(lo);
            entry.upper = static_cast<float>(hi);
        }
    }

    int m_root;
    FastRules m_rules;
    std::chrono::steady_clock::time_point m_deadline;
    std::size_t m_mask;
    std::vector<TTEntry> m_tt;
    std::uint64_t m_nodes{0};
    bool m_timed_out{false};
};

double novice_progress_value(const Position &pos, Side perspective,
                             const Ruleset &rules) noexcept
{
    auto simple = [&](Side s) {
        const std::size_t idx = side_index(s);
        double v = static_cast<double>(pos.finished[idx]) * 40.0;
        for (int step = 1; step <= rules.route_length; ++step) {
            if (pos.has_piece(s, step)) {
                v += static_cast<double>(step) * 2.4;
                if (rules.is_rosette(step))
                    v += 2.5;
            }
        }
        return v;
    };
    return simple(perspective) - simple(opponent(perspective));
}

std::string move_label(const Move &m)
{
    std::ostringstream os;
    if (m.from == 0)
        os << "entering on square " << m.to;
    else if (m.finishes_piece)
        os << "bearing off from square " << m.from;
    else
        os << "moving from square " << m.from << " to " << m.to;
    return os.str();
}

} // namespace

double evaluate(const Position &pos, Side perspective, const Ruleset &rules) noexcept
{
    if (pos.phase == Phase::Finished) {
        if (pos.winner == perspective)
            return 10000.0;
        if (pos.winner == opponent(perspective))
            return -10000.0;
    }
    const FastRules fr(rules);
    return eval_raw_diff(to_fast(pos), static_cast<int>(side_index(perspective)), fr);
}

MoveDecision choose_move(const Position &pos, const SearchConfig &config,
                         const Ruleset &rules)
{
    MoveDecision decision;
    const auto moves = legal_moves(pos, rules);
    if (moves.empty())
        return decision;

    const Side root = pos.active_side;
    const int root_idx = static_cast<int>(side_index(root));

    if (config.difficulty == Difficulty::Novice) {
        std::mt19937_64 rng(config.seed != 0 ? config.seed : std::random_device{}());
        std::normal_distribution<double> jitter(0.0, 5.5);

        decision.ranked_moves.reserve(moves.size());
        for (const auto &m : moves) {
            const auto after = apply_move(pos, m, rules).next;
            double s = novice_progress_value(after, root, rules);
            if (m.captures)
                s += 3.5;
            if (m.lands_on_rosette)
                s += 4.0;
            if (after.phase == Phase::Finished && after.winner == root)
                s += 10000.0;
            s += jitter(rng);
            decision.ranked_moves.push_back(ScoredMove{m, s});
        }
        std::sort(decision.ranked_moves.begin(), decision.ranked_moves.end(),
                  [](const ScoredMove &a, const ScoredMove &b) { return a.score > b.score; });
        decision.best_move = decision.ranked_moves.front().move;
        decision.depth_reached = 1;
        decision.nodes_visited = moves.size();
        return decision;
    }

    int max_depth = 1;
    std::size_t tt_bits = 14;
    std::chrono::milliseconds budget = config.time_budget;
    switch (config.difficulty) {
    case Difficulty::Novice: max_depth = 1; break;
    case Difficulty::Apprentice:
        max_depth = 1;
        tt_bits = 12;
        budget = std::min(budget, std::chrono::milliseconds(60));
        break;
    case Difficulty::Scribe:
        max_depth = 2;
        tt_bits = 15;
        budget = std::min(budget, std::chrono::milliseconds(140));
        break;
    case Difficulty::Master:
        max_depth = 7;
        tt_bits = 18; // 262,144 entries (4 MB), reused across all iterative deepening depths
        break;
    }

    const FastRules fr(rules);
    const FastState root_state = to_fast(pos);

    // Order root moves heuristically first so iterative deepening always has a strong baseline.
    std::vector<ScoredMove> current_ranking;
    current_ranking.reserve(moves.size());
    for (const auto &m : moves) {
        const FastState next = apply_fast_move(root_state, m.from, m.to, fr);
        current_ranking.push_back(ScoredMove{m, eval_bounded(next, root_idx, fr) * 100.0});
    }
    std::sort(current_ranking.begin(), current_ranking.end(),
              [](const ScoredMove &a, const ScoredMove &b) { return a.score > b.score; });

    decision.ranked_moves = current_ranking;
    decision.best_move = current_ranking.front().move;
    decision.depth_reached = 1;
    decision.nodes_visited = moves.size();

    if (moves.size() == 1)
        return decision;

    const auto start = std::chrono::steady_clock::now();
    const auto deadline = start + budget;

    // Allocate the transposition table ONCE and reuse it across all depths!
    FastExpectiminimax searcher(root_idx, fr, deadline, tt_bits);

    for (int d = 1; d <= max_depth; ++d) {
        std::vector<ScoredMove> iteration;
        iteration.reserve(current_ranking.size());

        bool completed = true;
        double alpha = -1.0;
        for (std::size_t idx = 0; idx < current_ranking.size(); ++idx) {
            const auto &entry = current_ranking[idx];
            const FastState next = apply_fast_move(root_state, entry.move.from, entry.move.to, fr);
            // Keep full window on the top 2 moves when explaining so runner-up score stays informative,
            // otherwise use alpha-beta window for maximum pruning speed.
            const double search_alpha = (idx < 2) ? -1.0 : (alpha - 1e-6);
            const double val = searcher.search_chance(next, d, search_alpha, 1.0);
            if (searcher.timed_out()) {
                completed = false;
                break;
            }
            if (val > alpha)
                alpha = val;
            iteration.push_back(ScoredMove{entry.move, val * 100.0});
        }

        decision.nodes_visited = moves.size() + searcher.nodes();
        if (completed) {
            std::sort(iteration.begin(), iteration.end(),
                      [](const ScoredMove &a, const ScoredMove &b) { return a.score > b.score; });
            current_ranking = std::move(iteration);
            decision.ranked_moves = current_ranking;
            decision.best_move = current_ranking.front().move;
            decision.depth_reached = d + 1;
        }
        if (!completed || std::chrono::steady_clock::now() >= deadline)
            break;
    }

    return decision;
}

MoveExplanation explain_move(const Position &pos, Difficulty analysis_level,
                             const Ruleset &rules)
{
    MoveExplanation out;
    SearchConfig cfg;
    cfg.difficulty = analysis_level;
    cfg.seed = 42;
    const auto decision = choose_move(pos, cfg, rules);
    out.ranked_moves = decision.ranked_moves;

    if (!decision.best_move) {
        out.summary = "No legal moves are available for this roll.";
        return out;
    }

    const Move best = *decision.best_move;
    out.recommended = best;
    const Side side = pos.active_side;
    const Side opp = opponent(side);

    if (decision.ranked_moves.size() == 1) {
        std::ostringstream os;
        os << "Your only legal move is " << move_label(best) << ".";
        if (best.finishes_piece)
            os << " It brings a counter safely home.";
        else if (best.lands_on_rosette)
            os << " Landing on the flower earns you another throw.";
        out.summary = os.str();
        return out;
    }

    const Move alt = decision.ranked_moves[1].move;
    out.alternative = alt;

    const Position after_best = apply_move(pos, best, rules).next;
    const Position after_alt = apply_move(pos, alt, rules).next;

    std::ostringstream os;

    if (after_best.phase == Phase::Finished && after_best.winner == side) {
        os << "Bearing off from square " << best.from << " brings your seventh counter home and wins the match.";
        out.summary = os.str();
        return out;
    }

    if (rules.is_safe_rosette(best.to)) {
        os << "Taking the central flower from "
           << (best.from == 0 ? "reserve" : "square " + std::to_string(best.from))
           << " gives you another throw and keeps this counter safe from capture.";
    } else if (best.finishes_piece) {
        os << "Bearing off from square " << best.from
           << " secures a counter permanently on an exact throw.";
    } else if (best.captures && best.lands_on_rosette) {
        os << "Capturing on square " << best.to
           << " sends the opponent back to reserve and earns another roll.";
    } else if (best.captures) {
        os << "Capturing on square " << best.to << " from "
           << (best.from == 0 ? "reserve" : "square " + std::to_string(best.from))
           << " sends your opponent's counter all the way back to reserve.";
    } else if (best.lands_on_rosette) {
        os << "Landing on the flower at square " << best.to
           << " gives you another throw immediately.";
    } else if (best.from > 0 && rules.is_shared(best.from) && !rules.is_safe_rosette(best.from)
               && single_roll_capture_prob(pos, opp, best.from, rules) > 0.0
               && (!rules.is_shared(best.to) || single_roll_capture_prob(after_best, opp, best.to, rules)
                                                < single_roll_capture_prob(pos, opp, best.from, rules))) {
        const int threat_roll = likeliest_capture_roll(pos, opp, best.from, rules);
        os << "Advancing from square " << best.from << " to " << best.to
           << " moves this counter out of danger";
        if (threat_roll > 0)
            os << " (your opponent could capture it on square " << best.from << " with a " << threat_roll << ")";
        os << ".";
    } else if (!best.finishes_piece && best.to > rules.shared_last_step && best.from <= rules.shared_last_step) {
        os << "Moving from square " << best.from << " to " << best.to
           << " carries your counter safely out of the shared row.";
    } else {
        os << "Consider " << move_label(best) << " to build the strongest position.";
    }

    const int alt_counter_roll = (!alt.finishes_piece)
        ? likeliest_capture_roll(after_alt, opp, alt.to, rules)
        : 0;

    if (alt.captures && alt_counter_roll > 0 && !best.captures) {
        os << " If you capture on square " << alt.to
           << " instead, your opponent can take it back with a " << alt_counter_roll << ".";
    } else if (alt_counter_roll > 0 && !best.finishes_piece
               && single_roll_capture_prob(after_best, opp, best.to, rules) < single_roll_capture_prob(after_alt, opp, alt.to, rules)) {
        os << " By contrast, " << move_label(alt)
           << " leaves that counter open to capture on a " << alt_counter_roll << ".";
    } else if (alt.from == best.from) {
    } else if (decision.ranked_moves[0].score - decision.ranked_moves[1].score < 1.5) {
        os << " Alternatively, " << move_label(alt) << " is nearly as strong.";
    } else {
        os << " It rates ahead of " << move_label(alt) << ".";
    }

    out.summary = os.str();
    return out;
}

std::string_view difficulty_to_string(Difficulty d) noexcept
{
    switch (d) {
    case Difficulty::Novice: return "novice";
    case Difficulty::Apprentice: return "apprentice";
    case Difficulty::Scribe: return "scribe";
    case Difficulty::Master: return "master";
    }
    return "apprentice";
}

std::optional<Difficulty> difficulty_from_string(std::string_view s) noexcept
{
    if (s == "novice") return Difficulty::Novice;
    if (s == "apprentice") return Difficulty::Apprentice;
    if (s == "scribe") return Difficulty::Scribe;
    if (s == "master") return Difficulty::Master;
    return std::nullopt;
}

} // namespace ur::ai
