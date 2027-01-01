#include "model.h"
#include "rules.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

double probability(const ur::Position &pos, const ur::Ruleset &rules)
{
    if (pos.winner)
        return *pos.winner == ur::Side::lower ? 1.0 : 0.0;
    const auto player = [&](int side) {
        return ur::ai::model::Player{pos.board[side], pos.reserve[side],
                                    rules.pieces_per_player - pos.finished[side]};
    };
    const int us = static_cast<int>(ur::side_index(pos.active_side));
    const double value = ur::ai::model::endgame(player(us), player(1 - us), rules.zero_rolls_four);
    return us == 1 ? value : 1.0 - value;
}

// Verify the Bellman equation using the game's public rules, independently of
// both the training tool's coordinate conversion and the AI's fast move code.
double expected(const ur::Position &pos, const ur::Ruleset &rules)
{
    double sum = 0;
    for (int tips = 0; tips <= rules.dice_count; ++tips) {
        auto roll = ur::DiceRoll::from_pattern((1u << tips) - 1);
        auto rolled = ur::apply_roll(pos, roll, rules).next;
        double best = 0;
        if (rolled.phase == ur::Phase::AwaitingRoll) {
            best = probability(rolled, rules);
        } else {
            for (const auto &move : ur::legal_moves(rolled, rules))
                best = std::max(best, probability(ur::apply_move(rolled, move, rules).next, rules));
        }
        constexpr int four[] = {1, 4, 6, 4, 1};
        constexpr int three[] = {1, 3, 3, 1};
        sum += best * (rules.dice_count == 3 ? three[tips] : four[tips]);
    }
    return sum / (1 << rules.dice_count);
}

bool verify(const ur::Ruleset &rules, int expected_count)
{
    constexpr int limit = ur::ai::model::endgame_limit;
    std::vector<unsigned> masks[limit];
    for (unsigned mask = 0; mask < (1u << rules.route_length); ++mask) {
        for (int n = std::max(1, std::popcount(mask)); n < limit; ++n)
            masks[n].push_back(mask << 1);
    }

    int checked = 0;
    double worst = 0;
    auto pos = ur::starting_position(ur::Side::lower, rules);
    for (int a = 1; a < limit; ++a) {
        for (int b = 1; a + b <= limit; ++b) {
            pos.finished = {7 - a, 7 - b};
            for (auto upper : masks[a]) {
                unsigned blocked = 0;
                for (int step = 1; step <= rules.route_length; ++step) {
                    if (upper & (1u << step))
                        blocked |= 1u << rules.opponent_step(step);
                }
                for (auto lower : masks[b]) {
                    if (lower & blocked)
                        continue;
                    pos.board = {upper, lower};
                    pos.reserve = {a - std::popcount(upper), b - std::popcount(lower)};
                    worst = std::max(worst, std::abs(probability(pos, rules) - expected(pos, rules)));
                    ++checked;
                }
            }
        }
    }
    std::cout << rules.id << " checked " << checked << ", maximum residual " << worst << '\n';
    // Quantization affects both the position and its successors.
    return checked == expected_count && worst <= 1.01 / 65535;
}

} // namespace

int main()
{
    const bool finkel = verify(ur::finkel_rules(), 143339);
    const bool masters = verify(ur::masters_rules(), 259356);
    return finkel && masters ? 0 : 1;
}
