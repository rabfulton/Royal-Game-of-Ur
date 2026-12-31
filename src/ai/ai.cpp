#include "ai.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>
#include <sstream>
#include <unordered_map>

namespace ur::ai {

namespace {

// Exact 4-tetrahedral-die probabilities for totals 0..4: 1, 4, 6, 4, 1 out of 16.
constexpr std::array<double, 5> kRollProb = {
    1.0 / 16.0,
    4.0 / 16.0,
    6.0 / 16.0,
    4.0 / 16.0,
    1.0 / 16.0,
};

// Representative patterns for totals 0..4 (only total matters for rules).
constexpr std::array<std::uint8_t, 5> kRepresentativePattern = {0, 1, 3, 7, 15};

constexpr double kWinScore = 10000.0;

// Probability that `attacker` captures a counter sitting on `target_step` on their next roll.
double single_roll_capture_prob(const Position &pos, Side attacker, int target_step,
                                const Ruleset &rules) noexcept
{
    if (!rules.is_shared(target_step) || rules.is_safe_rosette(target_step))
        return 0.0;
    double prob = 0.0;
    for (int d = 1; d <= 4; ++d) {
        const int origin = target_step - d;
        if (origin >= 1 && pos.has_piece(attacker, origin))
            prob += kRollProb[static_cast<std::size_t>(d)];
    }
    return prob;
}

// Return the most likely roll distance (1..4) with which `attacker` can capture `target_step`.
int likeliest_capture_roll(const Position &pos, Side attacker, int target_step,
                           const Ruleset &rules) noexcept
{
    if (!rules.is_shared(target_step) || rules.is_safe_rosette(target_step))
        return 0;
    int best_d = 0;
    double best_p = 0.0;
    for (int d = 1; d <= 4; ++d) {
        const int origin = target_step - d;
        if (origin >= 1 && pos.has_piece(attacker, origin) && kRollProb[d] > best_p) {
            best_p = kRollProb[d];
            best_d = d;
        }
    }
    return best_d;
}

double side_value(const Position &pos, Side s, const Ruleset &rules) noexcept
{
    const std::size_t idx = side_index(s);
    const Side opp = opponent(s);

    double score = 0.0;
    // Counters already borne off are the primary objective; bearing off from 14
    // saves an expected ~4 turns waiting for an exact 1.
    score += static_cast<double>(pos.finished[idx]) * 56.0;

    int shared_count = 0;
    for (int step = 1; step <= rules.route_length; ++step) {
        if (!pos.has_piece(s, step))
            continue;

        // Progress value: non-linear so advancing past the shared battlefield is prized.
        double progress = static_cast<double>(step) * 2.15;
        if (step > rules.shared_last_step)
            progress += 9.5; // Safely escaped the shared battlefield into exit lane.
        score += progress;

        if (rules.is_safe_rosette(step)) {
            // Controlling the central protected rosette blocks the opponent and is immune.
            score += 13.5;
        } else if (rules.is_rosette(step)) {
            score += 3.0;
        }

        if (rules.is_shared(step) && !rules.is_safe_rosette(step)) {
            ++shared_count;
            const double risk = single_roll_capture_prob(pos, opp, step, rules);
            // Losing an advanced piece hurts proportionally to its progress!
            const double loss_cost = 6.0 + static_cast<double>(step) * 2.25;
            score -= risk * loss_cost * 0.92;
        }

        // Potential to land on a rosette next roll.
        for (int r : rules.rosette_steps) {
            const int dist = r - step;
            if (dist >= 1 && dist <= 4 && !pos.has_piece(s, r)) {
                const bool blocked_central = rules.is_safe_rosette(r) && pos.has_piece(opp, r);
                if (!blocked_central)
                    score += kRollProb[static_cast<std::size_t>(dist)] * (rules.is_safe_rosette(r) ? 4.2 : 2.1);
            }
        }
    }

    // Having at least one piece ready to enter or flexible reserve avoids dead turns.
    if (pos.reserve[idx] > 0) {
        if (!pos.has_piece(s, 4))
            score += kRollProb[4] * 2.0; // Can jump directly onto first rosette on a 4.
        // Slight penalty for sitting on too many un-entered pieces late.
        score -= static_cast<double>(pos.reserve[idx]) * 0.35;
    }

    // Bonus for having pieces positioned to threaten opponent counters.
    for (int step = rules.shared_first_step; step <= rules.shared_last_step; ++step) {
        if (rules.is_safe_rosette(step))
            continue;
        if (pos.has_piece(opp, step)) {
            const double threat = single_roll_capture_prob(pos, s, step, rules);
            score += threat * (2.5 + static_cast<double>(step) * 0.55);
        }
    }

    // Mild tempo bonus if it's currently this side's turn to roll.
    if (pos.phase == Phase::AwaitingRoll && pos.active_side == s)
        score += 3.5;

    (void)shared_count;
    return score;
}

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

struct TTKey {
    std::uint64_t hash;
    int depth;
    bool is_chance;
    bool operator==(const TTKey &) const = default;
};

struct TTKeyHash {
    std::size_t operator()(const TTKey &k) const noexcept
    {
        return static_cast<std::size_t>(k.hash ^ (static_cast<std::uint64_t>(k.depth) * 0x9e3779b97f4a7c15ull)
                                        ^ (k.is_chance ? 0x517cc1b727220a95ull : 0ull));
    }
};

class ExpectiminimaxSearcher {
public:
    ExpectiminimaxSearcher(Side root, const Ruleset &rules,
                           std::chrono::steady_clock::time_point deadline)
        : m_root(root), m_rules(rules), m_deadline(deadline)
    {
        m_tt.reserve(16384);
    }

    std::uint64_t nodes() const noexcept { return m_nodes; }
    bool timed_out() const noexcept { return m_timed_out; }

    double search_chance(const Position &pos, int depth)
    {
        ++m_nodes;
        if ((m_nodes & 1023u) == 0 && std::chrono::steady_clock::now() >= m_deadline) {
            m_timed_out = true;
            return evaluate(pos, m_root, m_rules);
        }

        if (pos.phase == Phase::Finished) {
            if (pos.winner == m_root)
                return kWinScore + static_cast<double>(depth) * 10.0;
            return -kWinScore - static_cast<double>(depth) * 10.0;
        }
        if (depth <= 0)
            return evaluate(pos, m_root, m_rules);

        const TTKey key{pos.state_hash(), depth, true};
        if (auto it = m_tt.find(key); it != m_tt.end())
            return it->second;

        double expected = 0.0;
        for (int total = 0; total <= 4; ++total) {
            const auto roll = DiceRoll::from_pattern(kRepresentativePattern[static_cast<std::size_t>(total)]);
            const auto rolled = apply_roll(pos, roll, m_rules);
            double branch_val = 0.0;
            if (rolled.next.phase == Phase::AwaitingRoll) {
                // Roll 0 or no legal moves -> turn passed to opponent.
                branch_val = search_chance(rolled.next, depth - 1);
            } else {
                branch_val = search_decision(rolled.next, depth);
            }
            expected += kRollProb[static_cast<std::size_t>(total)] * branch_val;
            if (m_timed_out)
                return expected;
        }

        if (m_tt.size() < 200000)
            m_tt.emplace(key, expected);
        return expected;
    }

    double search_decision(const Position &pos, int depth)
    {
        ++m_nodes;
        if (pos.phase == Phase::Finished)
            return pos.winner == m_root ? kWinScore : -kWinScore;

        const auto moves = legal_moves(pos, m_rules);
        if (moves.empty()) {
            Position passed = pos;
            passed.phase = Phase::AwaitingRoll;
            passed.active_side = opponent(pos.active_side);
            passed.current_roll = std::nullopt;
            return search_chance(passed, depth - 1);
        }

        const bool maximizing = (pos.active_side == m_root);
        double best = maximizing ? -std::numeric_limits<double>::infinity()
                                 : std::numeric_limits<double>::infinity();

        for (const auto &m : moves) {
            const auto next = apply_move(pos, m, m_rules).next;
            // Bonus roll keeps active_side the same, still consumes 1 ply so depth always terminates.
            const double val = search_chance(next, depth - 1);
            if (maximizing)
                best = std::max(best, val);
            else
                best = std::min(best, val);
            if (m_timed_out)
                break;
        }
        return best;
    }

private:
    Side m_root;
    Ruleset m_rules;
    std::chrono::steady_clock::time_point m_deadline;
    std::unordered_map<TTKey, double, TTKeyHash> m_tt;
    std::uint64_t m_nodes{0};
    bool m_timed_out{false};
};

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
            return kWinScore;
        if (pos.winner == opponent(perspective))
            return -kWinScore;
    }
    return side_value(pos, perspective, rules) - side_value(pos, opponent(perspective), rules);
}

MoveDecision choose_move(const Position &pos, const SearchConfig &config,
                         const Ruleset &rules)
{
    MoveDecision decision;
    const auto moves = legal_moves(pos, rules);
    if (moves.empty())
        return decision;

    const Side root = pos.active_side;

    if (config.difficulty == Difficulty::Novice) {
        std::mt19937_64 rng(config.seed != 0 ? config.seed : std::random_device{}());
        std::normal_distribution<double> jitter(0.0, 5.5);

        decision.ranked_moves.reserve(moves.size());
        for (const auto &m : moves) {
            const auto after = apply_move(pos, m, rules).next;
            double s = novice_progress_value(after, root, rules);
            if (m.captures)
                s += 3.5; // Novice notices some captures, misses deeper tactics.
            if (m.lands_on_rosette)
                s += 4.0;
            if (after.phase == Phase::Finished && after.winner == root)
                s += kWinScore;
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

    int target_depth = 1;
    std::chrono::milliseconds budget = config.time_budget;
    switch (config.difficulty) {
    case Difficulty::Novice: target_depth = 1; break;
    case Difficulty::Apprentice: target_depth = 1; budget = std::chrono::milliseconds(80); break;
    case Difficulty::Scribe: target_depth = 2; budget = std::chrono::milliseconds(160); break;
    case Difficulty::Master: target_depth = 3; break;
    }

    const auto start = std::chrono::steady_clock::now();
    const auto deadline = start + budget;

    // Order moves heuristically first so iterative deepening always has a solid baseline.
    std::vector<ScoredMove> current_ranking;
    current_ranking.reserve(moves.size());
    for (const auto &m : moves) {
        const auto next = apply_move(pos, m, rules).next;
        current_ranking.push_back(ScoredMove{m, evaluate(next, root, rules)});
    }
    std::sort(current_ranking.begin(), current_ranking.end(),
              [](const ScoredMove &a, const ScoredMove &b) { return a.score > b.score; });

    decision.ranked_moves = current_ranking;
    decision.best_move = current_ranking.front().move;
    decision.depth_reached = 1;
    decision.nodes_visited = moves.size();

    if (moves.size() == 1)
        return decision;

    // Iterative deepening from depth 1 up to target_depth (Master can extend to 4 if fast).
    const int max_depth = (config.difficulty == Difficulty::Master) ? 4 : target_depth;
    for (int d = 1; d <= max_depth; ++d) {
        ExpectiminimaxSearcher searcher(root, rules, deadline);
        std::vector<ScoredMove> iteration;
        iteration.reserve(current_ranking.size());

        bool completed = true;
        for (const auto &entry : current_ranking) {
            const auto next = apply_move(pos, entry.move, rules).next;
            const double val = searcher.search_chance(next, d);
            if (searcher.timed_out()) {
                completed = false;
                break;
            }
            iteration.push_back(ScoredMove{entry.move, val});
        }

        decision.nodes_visited += searcher.nodes();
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

    // Primary reason for the recommended move.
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
    } else if (best.to > rules.shared_last_step && best.from <= rules.shared_last_step) {
        os << "Moving from square " << best.from << " to " << best.to
           << " carries your counter safely out of the shared row.";
    } else {
        os << "Consider " << move_label(best) << " to build the strongest position.";
    }

    // Concrete contrast with the runner-up move.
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
        // Same origin impossible since roll is fixed, ignore.
    } else if (decision.ranked_moves[0].score - decision.ranked_moves[1].score < 1.5) {
        os << " " << "Alternatively, " << move_label(alt) << " is nearly as strong.";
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
