#include "replay.h"
#include "rules.h"

#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>

namespace {

int failures = 0;

void check(bool cond, const char *msg)
{
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++failures;
    }
}

void test_dice_patterns()
{
    std::array<int, 5> counts{0, 0, 0, 0, 0};
    for (std::uint8_t p = 0; p < 16; ++p) {
        const auto d = ur::DiceRoll::from_pattern(p);
        check(d.pattern() == p, "Dice pattern roundtrip");
        check(d.total() >= 0 && d.total() <= 4, "Dice total range");
        ++counts[static_cast<std::size_t>(d.total())];
    }
    const std::array<int, 5> expected{1, 4, 6, 4, 1};
    check(counts == expected, "Dice probability distribution 1,4,6,4,1");
}

void test_opening_roll_off()
{
    auto pos = ur::initial_position(ur::Side::lower);
    check(pos.phase == ur::Phase::OpeningRollOff, "Starts in OpeningRollOff");
    check(pos.active_side == ur::Side::lower, "Lower rolls first");

    // Tie: lower rolls 2, upper rolls 2 -> tie, reroll.
    auto r1 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3)); // total 2
    check(r1.ok && r1.next.phase == ur::Phase::OpeningRollOff, "Still OpeningRollOff after first roll");
    check(r1.next.active_side == ur::Side::upper, "Upper rolls second");

    auto r2 = ur::apply_roll(r1.next, ur::DiceRoll::from_pattern(5)); // total 2
    check(r2.ok && r2.next.phase == ur::Phase::OpeningRollOff, "Tie stays in OpeningRollOff");
    check(r2.events.size() == 2 && r2.events[1].kind == ur::EventKind::OpeningTied, "OpeningTied event");

    // Reroll: lower rolls 1, upper rolls 3 -> upper wins and rolls afresh!
    auto r3 = ur::apply_roll(r2.next, ur::DiceRoll::from_pattern(1)); // total 1
    auto r4 = ur::apply_roll(r3.next, ur::DiceRoll::from_pattern(7)); // total 3
    check(r4.ok && r4.next.phase == ur::Phase::AwaitingRoll, "Opening decided -> AwaitingRoll");
    check(r4.next.active_side == ur::Side::upper, "Higher roller starts");
    check(!r4.next.current_roll.has_value(), "Winner rolls afresh for first turn");
}

void test_zero_pass_and_entry()
{
    auto pos = ur::starting_position(ur::Side::lower);
    auto zero = ur::apply_roll(pos, ur::DiceRoll::from_pattern(0));
    check(zero.ok && zero.next.phase == ur::Phase::AwaitingRoll, "Zero auto-passes");
    check(zero.next.active_side == ur::Side::upper, "Turn switches on zero");
    check(zero.events.size() == 2 && zero.events[1].kind == ur::EventKind::TurnPassed, "TurnPassed emitted");

    // Upper rolls 2 -> can enter from reserve onto step 2.
    auto r2 = ur::apply_roll(zero.next, ur::DiceRoll::from_pattern(3));
    check(r2.ok && r2.next.phase == ur::Phase::AwaitingMove, "Awaiting move on roll 2");
    auto moves = ur::legal_moves(r2.next);
    check(moves.size() == 1 && moves[0].from == 0 && moves[0].to == 2, "Single entry move to step 2");

    auto moved = ur::apply_move(r2.next, moves[0]);
    check(moved.ok && moved.next.reserve[ur::side_index(ur::Side::upper)] == 6, "Reserve decremented");
    check(moved.next.has_piece(ur::Side::upper, 2), "Piece placed on step 2");
    check(moved.next.active_side == ur::Side::lower, "Non-rosette ends turn");
}

void test_rosette_bonus_and_friendly_block()
{
    auto pos = ur::starting_position(ur::Side::lower);
    // Roll 4 -> lands on step 4 rosette!
    auto r4 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(15));
    auto m4 = ur::apply_move_from(r4.next, 0);
    check(m4.ok && m4.next.has_piece(ur::Side::lower, 4), "Entered onto step 4 rosette");
    check(m4.next.active_side == ur::Side::lower && m4.next.phase == ur::Phase::AwaitingRoll,
          "Rosette grants extra roll to same side");

    // Roll 4 again: reserve->4 is blocked by friendly on 4, so only 4->8 (central rosette) is legal!
    auto r4b = ur::apply_roll(m4.next, ur::DiceRoll::from_pattern(15));
    check(ur::check_move_origin(r4b.next, 0) == ur::BlockedReason::OccupiedByFriendly,
          "Friendly block explained");
    auto moves = ur::legal_moves(r4b.next);
    check(moves.size() == 1 && moves[0].from == 4 && moves[0].to == 8 && moves[0].lands_on_rosette,
          "Only 4->8 central rosette legal");
    auto m8 = ur::apply_move(r4b.next, moves[0]);
    check(m8.ok && m8.next.has_piece(ur::Side::lower, 8) && m8.next.active_side == ur::Side::lower,
          "Central rosette grants extra roll");
}

void test_capture_and_central_rosette_protection()
{
    auto pos = ur::starting_position(ur::Side::lower);
    pos.reserve = {5, 5};
    pos.set_piece(ur::Side::upper, 6, true); // Vulnerable shared square
    pos.set_piece(ur::Side::upper, 8, true); // Protected central rosette
    pos.set_piece(ur::Side::lower, 4, true); // Can reach 6 with 2
    pos.set_piece(ur::Side::lower, 6, false);
    pos.set_piece(ur::Side::lower, 7, true); // Would reach 8 with 1 (blocked!)

    // Test protected central rosette on roll 1:
    auto r1 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(1));
    check(ur::check_move_origin(r1.next, 7) == ur::BlockedReason::ProtectedRosette,
          "Central rosette protects opponent piece");

    // Test capture on roll 2 (4 -> 6):
    auto r2 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3));
    auto moves = ur::legal_moves(r2.next);
    bool found_capture = false;
    for (const auto &m : moves) {
        if (m.from == 4 && m.to == 6 && m.captures)
            found_capture = true;
    }
    check(found_capture, "Capture on shared square 6 is legal");

    auto cap = ur::apply_move_from(r2.next, 4);
    check(cap.ok, "Capture move applied");
    check(cap.next.has_piece(ur::Side::lower, 6), "Attacker occupies square 6");
    check(!cap.next.has_piece(ur::Side::upper, 6), "Captured piece removed from board");
    check(cap.next.reserve[ur::side_index(ur::Side::upper)] == 6, "Captured piece returned to reserve");
}

void test_exact_exit_and_victory()
{
    auto pos = ur::starting_position(ur::Side::lower);
    pos.reserve = {0, 0};
    pos.finished = {6, 6};
    pos.set_piece(ur::Side::upper, 14, true);
    pos.set_piece(ur::Side::lower, 14, true);

    // Lower rolls 2 -> overshoots step 15 -> auto-pass!
    auto r2 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(3));
    check(r2.ok && r2.next.phase == ur::Phase::AwaitingRoll, "Overshoot with no other piece auto-passes");
    check(r2.next.active_side == ur::Side::upper, "Turn passed to upper");

    // Verify check_move_origin reports OvershootsExit when another piece keeps phase in AwaitingMove.
    auto pos2 = pos;
    pos2.set_piece(ur::Side::lower, 1, true);
    pos2.finished[ur::side_index(ur::Side::lower)] = 5;
    auto r2b = ur::apply_roll(pos2, ur::DiceRoll::from_pattern(3));
    check(ur::check_move_origin(r2b.next, 14) == ur::BlockedReason::OvershootsExit,
          "OvershootsExit reported for step 14 on roll 2");

    // Upper rolls 1 -> exact exit from 14 -> MatchWon!
    auto r1 = ur::apply_roll(r2.next, ur::DiceRoll::from_pattern(1));
    auto win = ur::apply_move_from(r1.next, 14);
    check(win.ok && win.next.phase == ur::Phase::Finished, "Exact exit finishes match");
    check(win.next.winner == ur::Side::upper, "Upper declared winner");
    check(win.next.finished[ur::side_index(ur::Side::upper)] == 7, "All 7 counters home");
}

void test_headless_match_replays_and_json()
{
    std::mt19937_64 rng(26002400);
    for (int game = 0; game < 50; ++game) {
        ur::MatchRecord rec;
        rec.mode = (game % 2 == 0) ? "two_players" : "vs_computer";
        rec.ai_difficulty = "scribe";
        rec.first_roller = (game % 2 == 0) ? ur::Side::lower : ur::Side::upper;

        auto pos = ur::initial_position(rec.first_roller);
        int safety_steps = 0;
        while (pos.phase != ur::Phase::Finished && safety_steps < 10000) {
            ++safety_steps;
            if (pos.phase == ur::Phase::OpeningRollOff || pos.phase == ur::Phase::AwaitingRoll) {
                const auto roll = ur::DiceRoll::random(rng);
                rec.actions.push_back(ur::RecordedAction::make_roll(roll));
                auto res = ur::apply_roll(pos, roll);
                check(res.ok, "Random match roll succeeded");
                pos = res.next;
            } else if (pos.phase == ur::Phase::AwaitingMove) {
                const auto moves = ur::legal_moves(pos);
                check(!moves.empty(), "AwaitingMove always has legal moves");
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                const auto chosen = moves[pick(rng)];
                rec.actions.push_back(ur::RecordedAction::make_move(chosen.from, chosen.to));
                auto res = ur::apply_move(pos, chosen);
                check(res.ok, "Random match move succeeded");
                pos = res.next;
            }
            // Conservation of pieces invariant: reserve + on_board + finished == 7 for both sides.
            for (auto s : {ur::Side::upper, ur::Side::lower}) {
                const int total = pos.reserve[ur::side_index(s)] + pos.on_board_count(s)
                    + pos.finished[ur::side_index(s)];
                check(total == 7, "Piece count conservation invariant");
            }
        }
        check(pos.phase == ur::Phase::Finished && pos.winner.has_value(),
              "Random match reached victory");

        // Roundtrip through portable JSON and replay from scratch.
        const std::string json = ur::serialize_match_json(rec);
        std::string parse_err;
        auto parsed = ur::deserialize_match_json(json, &parse_err);
        check(parsed.has_value(), "JSON deserialized cleanly");
        if (parsed) {
            check(*parsed == rec, "MatchRecord JSON roundtrip exact");
            auto replayed = ur::replay_match(*parsed);
            check(replayed.ok && replayed.final_position == pos,
                  "Replayed match matches live final position exactly");
        }
    }
}

void test_masters_ruleset_and_replay()
{
    const auto masters = ur::masters_rules();
    check(masters.dice_count == 3 && masters.route_length == 16 && masters.exit_step() == 17,
          "Masters dimensions are 3 dice, 16 squares, exit 17");
    check(masters.zero_rolls_four && !masters.is_safe_rosette(8),
          "Masters has 0->4 and no safe central rosette");

    // 3-die roll totals: 0b000 -> 4; 0b001 -> 1; 0b011 -> 2; 0b111 -> 3.
    check(ur::DiceRoll::from_pattern(0).total(masters) == 4, "Masters all-blank rolls 4");
    check(ur::DiceRoll::from_pattern(1).total(masters) == 1, "Masters 1 pale tip rolls 1");
    check(ur::DiceRoll::from_pattern(3).total(masters) == 2, "Masters 2 pale tips rolls 2");
    check(ur::DiceRoll::from_pattern(7).total(masters) == 3, "Masters 3 pale tips rolls 3");

    // Unsafe central rosette (step 8) can be captured and still grants an extra turn!
    auto pos = ur::starting_position(ur::Side::lower, masters);
    pos.reserve = {6, 6};
    pos.set_piece(ur::Side::upper, 8, true);
    pos.set_piece(ur::Side::lower, 6, true);
    auto r2 = ur::apply_roll(pos, ur::DiceRoll::from_pattern(0b011), masters); // roll 2
    auto cap8 = ur::apply_move_from(r2.next, 6, masters);
    check(cap8.ok, "Masters allows capturing opponent on central rosette 8");
    check(cap8.next.has_piece(ur::Side::lower, 8) && !cap8.next.has_piece(ur::Side::upper, 8),
          "Lower occupies 8 and Upper was sent back to reserve");
    check(cap8.next.reserve[ur::side_index(ur::Side::upper)] == 7, "Upper reserve restored to 7");
    check(cap8.next.active_side == ur::Side::lower, "Capturing on rosette 8 grants bonus roll");

    // Opposing end-loop capture: Upper on step 16 (6,0) is Lower's step 12 (6,0)!
    // Lower rolls all-blank (=4) from step 8 -> lands on 12, captures Upper's step 16, gets bonus roll!
    auto endPos = ur::starting_position(ur::Side::lower, masters);
    endPos.reserve = {6, 6};
    endPos.set_piece(ur::Side::upper, 16, true);
    endPos.set_piece(ur::Side::lower, 8, true);
    auto r4 = ur::apply_roll(endPos, ur::DiceRoll::from_pattern(0b000), masters); // all blank = 4
    check(r4.ok && r4.next.phase == ur::Phase::AwaitingMove, "All-blank roll=4 enters AwaitingMove");
    auto cap12 = ur::apply_move_from(r4.next, 8, masters);
    check(cap12.ok && cap12.next.has_piece(ur::Side::lower, 12)
              && !cap12.next.has_piece(ur::Side::upper, 16),
          "Lower step 12 captures Upper step 16 on shared end-loop rosette (6,0)");
    check(cap12.next.reserve[ur::side_index(ur::Side::upper)] == 7, "Captured end-loop piece returns to reserve");
    check(cap12.next.active_side == ur::Side::lower, "Rosette 12 grants bonus roll");

    // Exact exit at step 17: piece on 16 bears off on roll 1, overshoots on roll 2.
    auto exitPos = ur::starting_position(ur::Side::lower, masters);
    exitPos.reserve = {0, 0};
    exitPos.finished = {6, 6};
    exitPos.set_piece(ur::Side::upper, 16, true);
    exitPos.set_piece(ur::Side::lower, 16, true);
    auto rOvershoot = ur::apply_roll(exitPos, ur::DiceRoll::from_pattern(0b011), masters); // roll 2
    check(rOvershoot.ok && rOvershoot.next.phase == ur::Phase::AwaitingRoll
              && rOvershoot.next.active_side == ur::Side::upper,
          "Masters overshoot from step 16 on roll 2 passes turn");
    auto rWin = ur::apply_roll(rOvershoot.next, ur::DiceRoll::from_pattern(0b001), masters); // roll 1
    auto win = ur::apply_move_from(rWin.next, 16, masters);
    check(win.ok && win.next.phase == ur::Phase::Finished && win.next.winner == ur::Side::upper,
          "Exact exit from step 16 wins Masters match");

    // 25 full headless Masters games + JSON roundtrip + replay verification.
    std::mt19937_64 rng(99887766);
    for (int game = 0; game < 25; ++game) {
        ur::MatchRecord rec;
        rec.ruleset = "masters";
        rec.mode = "two_players";
        rec.first_roller = (game % 2 == 0) ? ur::Side::lower : ur::Side::upper;

        auto p = ur::initial_position(rec.first_roller, masters);
        int safety = 0;
        while (p.phase != ur::Phase::Finished && safety < 10000) {
            ++safety;
            if (p.phase == ur::Phase::OpeningRollOff || p.phase == ur::Phase::AwaitingRoll) {
                const auto roll = ur::DiceRoll::random(rng, masters);
                rec.actions.push_back(ur::RecordedAction::make_roll(roll));
                auto res = ur::apply_roll(p, roll, masters);
                check(res.ok, "Masters random roll ok");
                p = res.next;
            } else if (p.phase == ur::Phase::AwaitingMove) {
                const auto moves = ur::legal_moves(p, masters);
                check(!moves.empty(), "Masters AwaitingMove has legal moves");
                std::uniform_int_distribution<std::size_t> pick(0, moves.size() - 1);
                const auto chosen = moves[pick(rng)];
                rec.actions.push_back(ur::RecordedAction::make_move(chosen.from, chosen.to));
                auto res = ur::apply_move(p, chosen, masters);
                check(res.ok, "Masters random move ok");
                p = res.next;
            }
            for (auto s : {ur::Side::upper, ur::Side::lower}) {
                const int total = p.reserve[ur::side_index(s)] + p.on_board_count(s)
                    + p.finished[ur::side_index(s)];
                check(total == 7, "Masters piece conservation invariant");
            }
        }
        check(p.phase == ur::Phase::Finished && p.winner.has_value(),
              "Masters random match reached victory");

        const std::string json = ur::serialize_match_json(rec);
        auto parsed = ur::deserialize_match_json(json);
        check(parsed.has_value() && *parsed == rec, "Masters JSON roundtrip exact");
        if (parsed) {
            auto replayed = ur::replay_match(*parsed, masters);
            check(replayed.ok && replayed.final_position == p,
                  "Masters replay matches live final position exactly");
        }
    }
}

} // namespace

int main()
{
    test_dice_patterns();
    test_opening_roll_off();
    test_zero_pass_and_entry();
    test_rosette_bonus_and_friendly_block();
    test_capture_and_central_rosette_protection();
    test_exact_exit_and_victory();
    test_headless_match_replays_and_json();
    test_masters_ruleset_and_replay();

    if (failures > 0) {
        std::cerr << failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "All rules & replay tests passed.\n";
    return 0;
}
