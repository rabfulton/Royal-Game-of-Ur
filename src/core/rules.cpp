#include "rules.h"

#include <algorithm>
#include <bit>

namespace ur {

int Position::on_board_count(Side side) const noexcept
{
    return std::popcount(board[side_index(side)]);
}

std::optional<Side> Position::occupant_at(int column, int row, const Ruleset &rules) const noexcept
{
    for (Side side : {Side::upper, Side::lower}) {
        const auto step = square_to_step(side, column, row, rules);
        if (step && has_piece(side, *step))
            return side;
    }
    return std::nullopt;
}

std::uint64_t Position::state_hash() const noexcept
{
    // Pack canonical gameplay state (supports up to 16-square routes).
    std::uint64_t h = 0;
    h |= static_cast<std::uint64_t>((board[0] >> 1) & 0xFFFFu);
    h |= static_cast<std::uint64_t>((board[1] >> 1) & 0xFFFFu) << 16;
    h |= (static_cast<std::uint64_t>(reserve[0]) & 0xFu) << 32;
    h |= (static_cast<std::uint64_t>(reserve[1]) & 0xFu) << 36;
    h |= (static_cast<std::uint64_t>(finished[0]) & 0xFu) << 40;
    h |= (static_cast<std::uint64_t>(finished[1]) & 0xFu) << 44;
    h |= (static_cast<std::uint64_t>(side_index(active_side)) & 1u) << 48;
    h |= (static_cast<std::uint64_t>(phase) & 0x3u) << 49;
    if (current_roll) {
        h |= 1ull << 51;
        h |= (static_cast<std::uint64_t>(current_roll->pattern()) & 0xFu) << 52;
    }
    // SplitMix64 finalizer for uniform hash distribution.
    h ^= h >> 30;
    h *= 0xbf58476d1ce4e5b9ull;
    h ^= h >> 27;
    h *= 0x94d049bb133111ebull;
    h ^= h >> 31;
    return h;
}

std::optional<Square> step_to_square(Side side, int step, const Ruleset &rules) noexcept
{
    const auto r = route_for(side, rules);
    if (step < 1 || step > static_cast<int>(r.size()))
        return std::nullopt;
    return r[static_cast<std::size_t>(step - 1)];
}

std::optional<int> square_to_step(Side side, int column, int row, const Ruleset &rules) noexcept
{
    const auto r = route_for(side, rules);
    for (std::size_t i = 0; i < r.size(); ++i) {
        if (r[i].column == column && r[i].row == row)
            return static_cast<int>(i + 1);
    }
    return std::nullopt;
}

Position initial_position(Side first_roller, const Ruleset &rules) noexcept
{
    Position pos;
    pos.phase = Phase::OpeningRollOff;
    pos.active_side = first_roller;
    pos.reserve = {rules.pieces_per_player, rules.pieces_per_player};
    pos.finished = {0, 0};
    pos.board = {0, 0};
    pos.turn_number = 0;
    return pos;
}

Position starting_position(Side starter, const Ruleset &rules) noexcept
{
    Position pos = initial_position(starter, rules);
    pos.phase = Phase::AwaitingRoll;
    pos.active_side = starter;
    pos.turn_number = 1;
    return pos;
}

BlockedReason check_move_origin(const Position &pos, int from_step,
                                const Ruleset &rules) noexcept
{
    if (pos.phase == Phase::Finished)
        return BlockedReason::GameOver;
    if (pos.phase != Phase::AwaitingMove || !pos.current_roll)
        return BlockedReason::WrongPhase;

    const int roll = pos.current_roll->total(rules);
    if (roll <= 0)
        return BlockedReason::RollIsZero;

    const Side side = pos.active_side;
    const std::size_t idx = side_index(side);
    if (from_step == 0) {
        if (pos.reserve[idx] <= 0)
            return BlockedReason::NoPieceAtOrigin;
    } else if (from_step >= 1 && from_step <= rules.route_length) {
        if (!pos.has_piece(side, from_step))
            return BlockedReason::NoPieceAtOrigin;
    } else {
        return BlockedReason::NoPieceAtOrigin;
    }

    const int target = from_step + roll;
    if (target > rules.exit_step())
        return BlockedReason::OvershootsExit;

    if (target == rules.exit_step())
        return BlockedReason::None;

    if (pos.has_piece(side, target))
        return BlockedReason::OccupiedByFriendly;

    const Side opp = opponent(side);
    const int opp_target = rules.opponent_step(target);
    if (opp_target > 0 && pos.has_piece(opp, opp_target) && rules.is_safe_rosette(target))
        return BlockedReason::ProtectedRosette;

    return BlockedReason::None;
}

std::vector<Move> legal_moves(const Position &pos, const Ruleset &rules)
{
    std::vector<Move> moves;
    if (pos.phase != Phase::AwaitingMove || !pos.current_roll)
        return moves;

    const int roll = pos.current_roll->total(rules);
    if (roll <= 0)
        return moves;

    const Side side = pos.active_side;
    const Side opp = opponent(side);

    for (int from = 0; from <= rules.route_length; ++from) {
        if (check_move_origin(pos, from, rules) != BlockedReason::None)
            continue;
        const int to = from + roll;
        const bool finishes = (to == rules.exit_step());
        const int opp_to = finishes ? 0 : rules.opponent_step(to);
        const bool captures = opp_to > 0 && pos.has_piece(opp, opp_to);
        const bool rosette = !finishes && rules.is_rosette(to);
        moves.push_back(Move{side, from, to, captures, rosette, finishes});
    }
    return moves;
}

StepResult apply_roll(const Position &pos, DiceRoll roll, const Ruleset &rules)
{
    StepResult result;
    result.next = pos;

    if (pos.phase == Phase::OpeningRollOff) {
        const Side roller = pos.active_side;
        const std::size_t idx = side_index(roller);
        const Side other = opponent(roller);
        const std::size_t other_idx = side_index(other);

        result.next.opening_rolls[idx] = roll;
        result.next.current_roll = roll;
        result.events.push_back(TurnEvent{EventKind::OpeningRolled, roller, roll});

        if (!result.next.opening_rolls[other_idx].has_value()) {
            // Second player now rolls for the opening roll-off.
            result.next.active_side = other;
            result.ok = true;
            return result;
        }

        const int my_total = roll.total(rules);
        const int other_total = result.next.opening_rolls[other_idx]->total(rules);
        if (my_total == other_total) {
            result.events.push_back(TurnEvent{EventKind::OpeningTied, roller, roll});
            result.next.opening_rolls = {std::nullopt, std::nullopt};
            result.next.active_side = other;
            result.ok = true;
            return result;
        }

        const Side starter = my_total > other_total ? roller : other;
        result.next.phase = Phase::AwaitingRoll;
        result.next.active_side = starter;
        result.next.current_roll = std::nullopt;
        result.next.turn_number = 1;
        result.events.push_back(TurnEvent{EventKind::OpeningDecided, starter, roll});
        result.ok = true;
        return result;
    }

    if (pos.phase != Phase::AwaitingRoll)
        return result;

    result.next.current_roll = roll;
    result.next.phase = Phase::AwaitingMove;
    result.events.push_back(TurnEvent{EventKind::DiceRolled, pos.active_side, roll});

    if (roll.total(rules) == 0 || legal_moves(result.next, rules).empty()) {
        result.events.push_back(TurnEvent{EventKind::TurnPassed, pos.active_side, roll});
        result.next.phase = Phase::AwaitingRoll;
        result.next.active_side = opponent(pos.active_side);
        result.next.current_roll = std::nullopt;
        result.next.turn_number = pos.turn_number + 1;
    }

    result.ok = true;
    return result;
}

StepResult apply_move(const Position &pos, const Move &move, const Ruleset &rules)
{
    StepResult result;
    result.next = pos;

    if (pos.phase != Phase::AwaitingMove || !pos.current_roll)
        return result;
    if (move.side != pos.active_side)
        return result;
    if (move.to != move.from + pos.current_roll->total(rules))
        return result;
    if (check_move_origin(pos, move.from, rules) != BlockedReason::None)
        return result;

    const Side side = pos.active_side;
    const Side opp = opponent(side);
    const std::size_t idx = side_index(side);
    const std::size_t opp_idx = side_index(opp);

    if (move.from == 0)
        --result.next.reserve[idx];
    else
        result.next.set_piece(side, move.from, false);

    const bool finishes = (move.to == rules.exit_step());
    const int opp_to = finishes ? 0 : rules.opponent_step(move.to);
    const bool captures = opp_to > 0 && pos.has_piece(opp, opp_to);
    const bool rosette = !finishes && rules.is_rosette(move.to);

    if (captures) {
        result.next.set_piece(opp, opp_to, false);
        ++result.next.reserve[opp_idx];
        TurnEvent cap;
        cap.kind = EventKind::PieceCaptured;
        cap.side = side;
        cap.from = move.from;
        cap.to = move.to;
        cap.captured_side = opp;
        cap.captured_step = opp_to;
        result.events.push_back(cap);
    }

    if (finishes) {
        ++result.next.finished[idx];
        TurnEvent fin;
        fin.kind = EventKind::PieceFinished;
        fin.side = side;
        fin.from = move.from;
        fin.to = move.to;
        result.events.push_back(fin);
    } else {
        result.next.set_piece(side, move.to, true);
        TurnEvent moved;
        moved.kind = EventKind::PieceMoved;
        moved.side = side;
        moved.from = move.from;
        moved.to = move.to;
        result.events.push_back(moved);
    }

    result.next.current_roll = std::nullopt;

    if (result.next.finished[idx] >= rules.pieces_per_player) {
        result.next.phase = Phase::Finished;
        result.next.winner = side;
        result.events.push_back(TurnEvent{EventKind::MatchWon, side});
    } else if (rosette && rules.rosette_grants_extra_roll) {
        result.next.phase = Phase::AwaitingRoll;
        result.next.active_side = side;
        result.next.turn_number = pos.turn_number + 1;
        result.events.push_back(TurnEvent{EventKind::BonusRoll, side, {}, move.from, move.to});
    } else {
        result.next.phase = Phase::AwaitingRoll;
        result.next.active_side = opp;
        result.next.turn_number = pos.turn_number + 1;
    }

    result.ok = true;
    return result;
}

StepResult apply_move_from(const Position &pos, int from_step, const Ruleset &rules)
{
    if (pos.phase != Phase::AwaitingMove || !pos.current_roll)
        return {};
    const auto moves = legal_moves(pos, rules);
    for (const auto &m : moves) {
        if (m.from == from_step)
            return apply_move(pos, m, rules);
    }
    return {};
}

} // namespace ur
