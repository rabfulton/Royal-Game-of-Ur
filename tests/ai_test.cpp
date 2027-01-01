#include "ai.h"
#include "rules.h"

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
    // Puzzle 1: Immediate winning bear-off from square 14 on a roll of 1.
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {0, 0};
        pos.finished = {5, 6};
        pos.set_piece(ur::Side::lower, 14, true);
        pos.set_piece(ur::Side::upper, 5, true);
        pos.set_piece(ur::Side::upper, 10, true);
        // Also give lower another piece on step 2 so there are multiple legal moves.
        pos.finished[ur::side_index(ur::Side::lower)] = 6;
        // Adjust counts cleanly: 6 finished + 1 on step 14 = 7. Let's test 6 finished vs move:
        // Actually if 6 finished, only 1 piece left on board (14). Let's test 6 finished + 1 on 14?
        // Better: put 5 finished, 1 on 14, 1 on 2 -> bearing off 14 is still best!
        pos.finished = {5, 5};
        pos.set_piece(ur::Side::lower, 2, true);
        auto r = ur::apply_roll(pos, ur::DiceRoll::from_pattern(1));
        for (auto diff : {ur::ai::Difficulty::Apprentice, ur::ai::Difficulty::Scribe,
                          ur::ai::Difficulty::Master}) {
            auto d = ur::ai::choose_move(r.next, {diff, std::chrono::milliseconds(100), 1});
            check(d.best_move.has_value() && d.best_move->from == 14 && d.best_move->finishes_piece,
                  "AI prefers bearing off from 14");
        }
    }

    // Puzzle 2: Central rosette (step 8) vs vulnerable capture (step 6 -> 10 where opp sits on 8).
    {
        auto pos = ur::starting_position(ur::Side::lower);
        pos.reserve = {4, 4};
        pos.set_piece(ur::Side::lower, 6, true);  // Roll 2 -> central rosette (8)!
        pos.set_piece(ur::Side::lower, 9, true);  // Roll 2 -> captures upper on 11, but upper on 9 can recapture on 2!
        pos.set_piece(ur::Side::upper, 11, true);
        pos.set_piece(ur::Side::upper, 9, false); // Can't overlap lower on 9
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
        pos.reserve = {5, 4};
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
        pos.reserve = {4, 4};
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
    test_strength_benchmark();
    test_masters_ai();

    if (failures > 0) {
        std::cerr << failures << " AI test(s) failed\n";
        return 1;
    }
    std::cout << "All AI tests passed.\n";
    return 0;
}
