#include "ai.h"
#include "rules.h"

#include <cmath>
#include <iostream>
#include <random>

namespace {

int failures = 0;

void check(bool cond, const char *msg)
{
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++failures;
    }
}

void test_tactical_puzzles()
{
    // Puzzle 1: Secure a counter with an exact one.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {0, 0};
        pos.finished = {5, 5};
        pos.set_piece(ur::Side::lower, 14, true);
        pos.set_piece(ur::Side::lower, 2, true);
        pos.set_piece(ur::Side::upper, 5, true);
        pos.set_piece(ur::Side::upper, 10, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(1));
        for (auto diff : {ur::ai::Difficulty::Apprentice, ur::ai::Difficulty::Scribe,
                          ur::ai::Difficulty::Master}) {
            auto d = ur::ai::choose_move(r.next, {diff, std::chrono::milliseconds(100), 1});
            check(d.best_move.has_value() && d.best_move->from == 14 && d.best_move->finishes_piece,
                  "AI prefers bearing off from 14");
        }
    }

    // Puzzle 2: Central flower versus a capture vulnerable to recapture.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {4, 5};
        pos.set_piece(ur::Side::lower, 6, true);  // Roll 2 -> central rosette (8)!
        pos.set_piece(ur::Side::lower, 9, true);  // 9 -> 11 can be recaptured from 10.
        pos.set_piece(ur::Side::upper, 11, true);
        pos.set_piece(ur::Side::upper, 7, true);
        pos.set_piece(ur::Side::upper, 10, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3)); // roll 2

        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Scribe, std::chrono::milliseconds(150), 1});
        check(d.best_move.has_value() && d.best_move->to == 8,
              "Scribe claims central protected rosette on 8");

        auto exp = ur::ai::explain_move(r.next, ur::ai::Difficulty::Scribe);
        check(exp.recommended.has_value() && !exp.summary.empty(),
              "explain_move produces concrete summary");
        check(exp.summary.find("central flower") != std::string::npos
                  || exp.summary.find("flower") != std::string::npos,
              "explain_move mentions the central flower");
    }

    // Puzzle 3: Capture an advanced opponent piece on step 12 when safe.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {5, 5};
        pos.set_piece(ur::Side::lower, 10, true);
        pos.set_piece(ur::Side::lower, 1, true);
        pos.set_piece(ur::Side::upper, 12, true);
        pos.set_piece(ur::Side::upper, 2, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3)); // roll 2 -> 10 captures 12!

        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Apprentice, std::chrono::milliseconds(100), 1});
        check(d.best_move.has_value() && d.best_move->from == 10 && d.best_move->captures,
              "Apprentice captures advanced opponent on 12");
    }

    // Puzzle 4: Master holds the central safe rosette (8) while opponent has pieces behind it,
    // using a safe start-lane waiting move instead of abandoning square 8.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {5, 5};
        pos.set_piece(ur::Side::lower, 8, true);
        pos.set_piece(ur::Side::lower, 2, true); // Roll 2 -> hits rosette 4!
        pos.set_piece(ur::Side::upper, 6, true); // Threatening to take 8 on a 2 if vacated!
        pos.set_piece(ur::Side::upper, 5, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3)); // roll 2
        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Master, std::chrono::milliseconds(120), 1});
        check(d.best_move.has_value() && d.best_move->from != 8,
              "Master holds central rosette 8 while opponent threatens behind it");
    }

    // Puzzle 5: Escape an immediate 2-pip capture threat on an advanced shared piece
    // rather than making a passive start-lane move.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {5, 5};
        pos.set_piece(ur::Side::lower, 11, true); // Threatened by upper on 9 (2 = 6/16) and 10 (1 = 4/16)!
        pos.set_piece(ur::Side::lower, 1, true);
        pos.set_piece(ur::Side::upper, 9, true);
        pos.set_piece(ur::Side::upper, 10, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3)); // roll 2: 11->13 escapes safely!
        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Master, std::chrono::milliseconds(120), 1});
        check(d.best_move.has_value() && d.best_move->from == 11 && d.best_move->to == 13,
              "Master escapes threatened advanced piece on 11 into safe exit lane 13");
    }
}

void test_endgame_choices()
{
    using namespace ur;
    using ai::Difficulty;
    const ai::SearchConfig master{Difficulty::Master, std::chrono::milliseconds(0), 1};

    // Same roll and same two counters. Moving the opposition changes the
    // best plan. Check both the extra-roll and passed-turn perspectives.
    for (Side side : {Side::upper, Side::lower}) {
        for (int enemy : {4, 7}) {
            auto pos = starting_position(side);
            pos.reserve = {0, 0};
            pos.finished[side_index(side)] = 5;
            pos.finished[side_index(opponent(side))] = 6;
            pos.set_piece(side, 4, true);
            pos.set_piece(side, 11, true);
            pos.set_piece(opponent(side), enemy, true);
            auto rolled = apply_roll(pos, DiceRoll::from_pattern(15)).next;
            const auto d = ai::choose_move(rolled, master);
            check(d.best_move && d.best_move->from == (enemy == 7 ? 4 : 11),
                  "Master switches between taking the flower and bearing off");
            check(d.ranked_moves.size() == 2 && d.nodes_visited == 2,
                  "Solved positions need just one lookup per choice");
            for (const auto &entry : d.ranked_moves) {
                const double p = entry.score / 200 + 0.5;
                const double expected = entry.move.from == 4
                    ? (enemy == 7 ? 0.430958 : 0.493986)
                    : (enemy == 7 ? 0.327792 : 0.509660);
                check(std::abs(p - expected) < 0.00002, "Finkel endgame win probability");
            }
        }
    }

    const auto rules = masters_rules();
    auto pos = starting_position(Side::lower, rules);
    pos.finished = {6, 4};
    pos.reserve = {0, 1};
    pos.set_piece(Side::upper, 16, true);
    pos.set_piece(Side::lower, 8, true);
    pos.set_piece(Side::lower, 11, true);
    auto rolled = apply_roll(pos, DiceRoll::from_pattern(0), rules).next;
    const auto d = ai::choose_move(rolled, master, rules);
    check(d.best_move && d.best_move->to == 12 && d.best_move->captures
              && d.best_move->lands_on_rosette, "Masters all-blank roll captures on the reverse loop");
    check(d.nodes_visited == 3, "Masters includes the reserve choice in the endgame");
}

void test_search_and_variety()
{
    using namespace ur;
    using ai::Difficulty;
    // Six remaining counters. Bearing off reaches the table, but entering
    // from reserve keeps a 36.41% chance of winning versus 32.08%.
    auto pos = starting_position(Side::lower);
    pos.finished = {5, 3};
    pos.reserve = {0, 2};
    pos.set_piece(Side::upper, 1, true);
    pos.set_piece(Side::upper, 2, true);
    pos.set_piece(Side::lower, 9, true);
    pos.set_piece(Side::lower, 12, true);
    auto rolled = apply_roll(pos, DiceRoll::from_pattern(7)).next;
    const auto d = ai::choose_move(rolled, {Difficulty::Master});
    check(d.best_move && d.best_move->from == 0 && d.depth_reached > 1,
          "Master can prefer bringing in a reserve over entering a solved endgame");

    // With the last five Masters steps shared in opposite directions,
    // 13 -> 16 is stronger than 4 -> 7 (76.08% versus 71.78%).
    const auto rules = masters_rules();
    pos = starting_position(Side::lower, rules);
    pos.finished = {2, 5};
    pos.reserve = {2, 0};
    for (int step : {1, 4, 6})
        pos.set_piece(Side::upper, step, true);
    pos.set_piece(Side::lower, 4, true);
    pos.set_piece(Side::lower, 13, true);
    rolled = apply_roll(pos, DiceRoll::from_pattern(7), rules).next;
    const auto m = ai::choose_move(rolled, {Difficulty::Master}, rules);
    check(m.best_move && m.best_move->to == 16, "Master takes the last flower on the Masters loop");

    for (auto level : {Difficulty::Novice, Difficulty::Scribe}) {
        const ai::SearchConfig config{level, std::chrono::milliseconds(100), 1234};
        const auto first = ai::choose_move(rolled, config, rules);
        const auto second = ai::choose_move(rolled, config, rules);
        check(first.best_move && first.best_move == second.best_move, "Fixed seed reproduces play");
    }
}

void test_strength_benchmark()
{
    // Scribe should beat Novice decisively over an automated match series.
    std::mt19937_64 rng(1928378);
    int scribe_wins = 0;
    const int games = 24;

    for (int g = 0; g < games; ++g) {
        const ur::Side scribe_side = (g % 2 == 0) ? ur::Side::lower : ur::Side::upper;
        auto pos = ur::starting_position(ur::Side::lower);
        int turns = 0;
        while (pos.phase != ur::Phase::Finished && turns < 2000) {
            ++turns;
            if (pos.phase == ur::Phase::AwaitingRoll) {
                auto r = ur::apply_roll(pos, ur::DiceRoll::random(rng));
                check(r.ok, "Benchmark roll ok");
                pos = r.next;
            } else if (pos.phase == ur::Phase::AwaitingMove) {
                const bool is_scribe = (pos.active_side == scribe_side);
                ur::ai::SearchConfig cfg;
                cfg.difficulty = is_scribe ? ur::ai::Difficulty::Scribe : ur::ai::Difficulty::Novice;
                cfg.time_budget = std::chrono::milliseconds(60);
                cfg.seed = static_cast<std::uint64_t>(g * 10000 + turns + 1);
                auto decision = ur::ai::choose_move(pos, cfg);
                check(decision.best_move.has_value(), "AI always returns a move when legal moves exist");
                auto m = ur::apply_move(pos, *decision.best_move);
                check(m.ok, "AI chosen move is always legal");
                pos = m.next;
            }
        }
        check(pos.phase == ur::Phase::Finished, "Benchmark game completed");
        if (pos.winner == scribe_side)
            ++scribe_wins;
    }

    std::cout << "Benchmark: Scribe won " << scribe_wins << "/" << games << " against Novice.\n";
    check(scribe_wins > games / 2, "Scribe outperforms Novice");
}

void test_masters_ai()
{
    const auto masters = ur::masters_rules();

    // Puzzle M1: Head-to-head end-loop capture + rosette bonus!
    // Upper sits on step 16 (about to exit on a 1!). Lower has pieces on 10 and 1, rolls 2.
    // Moving 10 -> 12 captures Upper's step 16 AND lands on rosette 12 for a bonus throw!
    {
        auto pos = ur::starting_position(ur::Side::lower, masters);
        pos.reserve = {2, 2};
        pos.finished = {4, 3};
        pos.set_piece(ur::Side::upper, 16, true);
        pos.set_piece(ur::Side::lower, 10, true);
        pos.set_piece(ur::Side::lower, 1, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(0b011), masters); // roll 2
        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Master, std::chrono::milliseconds(150), 1}, masters);
        check(d.best_move.has_value() && d.best_move->from == 10 && d.best_move->to == 12
                  && d.best_move->captures && d.best_move->lands_on_rosette,
              "Masters AI captures opponent on step 16 via rosette 12");
        auto exp = ur::ai::explain_move(r.next, ur::ai::Difficulty::Scribe, masters);
        check(!exp.summary.empty(), "Masters explain_move produces summary");
    }

    // Puzzle M2: Unsafe central rosette capture on step 8!
    {
        auto pos = ur::starting_position(ur::Side::lower, masters);
        pos.reserve = {4, 4};
        pos.finished = {2, 1};
        pos.set_piece(ur::Side::upper, 8, true);
        pos.set_piece(ur::Side::lower, 6, true);
        pos.set_piece(ur::Side::lower, 1, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(0b011), masters); // roll 2
        auto d = ur::ai::choose_move(r.next, {ur::ai::Difficulty::Master, std::chrono::milliseconds(150), 1}, masters);
        check(d.best_move.has_value() && d.best_move->from == 6 && d.best_move->to == 8
                  && d.best_move->captures,
              "Masters AI captures opponent sitting on unsafe rosette 8");
    }

    // Benchmark: Scribe beats Novice under Masters rules over 16 games.
    std::mt19937_64 rng(772255);
    int scribe_wins = 0;
    const int games = 16;
    for (int g = 0; g < games; ++g) {
        const ur::Side scribe_side = (g % 2 == 0) ? ur::Side::lower : ur::Side::upper;
        auto pos = ur::starting_position(ur::Side::lower, masters);
        int turns = 0;
        while (pos.phase != ur::Phase::Finished && turns < 2000) {
            ++turns;
            if (pos.phase == ur::Phase::AwaitingRoll) {
                auto r = ur::apply_roll(pos, ur::DiceRoll::random(rng, masters), masters);
                check(r.ok, "Masters benchmark roll ok");
                pos = r.next;
            } else if (pos.phase == ur::Phase::AwaitingMove) {
                const bool is_scribe = (pos.active_side == scribe_side);
                ur::ai::SearchConfig cfg;
                cfg.difficulty = is_scribe ? ur::ai::Difficulty::Scribe : ur::ai::Difficulty::Novice;
                cfg.time_budget = std::chrono::milliseconds(60);
                cfg.seed = static_cast<std::uint64_t>(g * 10000 + turns + 1);
                auto decision = ur::ai::choose_move(pos, cfg, masters);
                check(decision.best_move.has_value(), "Masters AI returns legal move");
                auto m = ur::apply_move(pos, *decision.best_move, masters);
                check(m.ok, "Masters AI move is legal");
                pos = m.next;
            }
        }
        check(pos.phase == ur::Phase::Finished, "Masters benchmark game completed");
        if (pos.winner == scribe_side)
            ++scribe_wins;
    }
    std::cout << "Masters benchmark: Scribe won " << scribe_wins << "/" << games << " against Novice.\n";
    check(scribe_wins > games / 2, "Masters Scribe outperforms Novice");
}

} // namespace

int main()
{
    test_tactical_puzzles();
    test_endgame_choices();
    test_search_and_variety();
    test_strength_benchmark();
    test_masters_ai();

    if (failures > 0) {
        std::cerr << failures << " AI test(s) failed\n";
        return 1;
    }
    std::cout << "All AI tests passed.\n";
    return 0;
}
