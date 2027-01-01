#pragma once

#include "board.h"
#include "ruleset.h"

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace ur {

constexpr std::size_t side_index(Side side) noexcept
{
    return side == Side::upper ? 0 : 1;
}

constexpr Side opponent(Side side) noexcept
{
    return side == Side::upper ? Side::lower : Side::upper;
}

struct DiceRoll {
    std::array<bool, 4> dice{false, false, false, false};

    constexpr int total() const noexcept
    {
        return static_cast<int>(dice[0]) + static_cast<int>(dice[1])
            + static_cast<int>(dice[2]) + static_cast<int>(dice[3]);
    }

    constexpr int total(const Ruleset &rules) const noexcept
    {
        int sum = 0;
        for (int i = 0; i < rules.dice_count && i < 4; ++i)
            sum += static_cast<int>(dice[static_cast<std::size_t>(i)]);
        return rules.roll_value(sum);
    }

    constexpr std::uint8_t pattern() const noexcept
    {
        return static_cast<std::uint8_t>(
            (dice[0] ? 1u : 0u) | (dice[1] ? 2u : 0u)
            | (dice[2] ? 4u : 0u) | (dice[3] ? 8u : 0u));
    }

    static constexpr DiceRoll from_pattern(std::uint8_t mask) noexcept
    {
        return DiceRoll{{
            (mask & 1u) != 0,
            (mask & 2u) != 0,
            (mask & 4u) != 0,
            (mask & 8u) != 0,
        }};
    }

    template <typename Engine>
    static DiceRoll random(Engine &rng, const Ruleset &rules = finkel_rules())
    {
        const unsigned maxMask = (1u << rules.dice_count) - 1u;
        std::uniform_int_distribution<unsigned> dist(0, maxMask);
        return from_pattern(static_cast<std::uint8_t>(dist(rng)));
    }

    bool operator==(const DiceRoll &) const = default;
};

enum class Phase : std::uint8_t {
    OpeningRollOff,
    AwaitingRoll,
    AwaitingMove,
    Finished,
};

enum class BlockedReason : std::uint8_t {
    None,
    GameOver,
    WrongPhase,
    RollIsZero,
    NoPieceAtOrigin,
    OccupiedByFriendly,
    ProtectedRosette,
    OvershootsExit,
};

struct Move {
    Side side{Side::lower};
    int from{0}; // 0 = reserve, 1..14 = route step
    int to{0};   // 1..14 = route step, 15 = home
    bool captures{false};
    bool lands_on_rosette{false};
    bool finishes_piece{false};

    bool operator==(const Move &) const = default;
};

struct Position {
    Phase phase{Phase::OpeningRollOff};
    Side active_side{Side::lower};
    std::array<int, 2> reserve{7, 7};
    std::array<int, 2> finished{0, 0};
    // Bit s (1..route_length) is set when that side has a counter on 1-based step s.
    std::array<std::uint32_t, 2> board{0, 0};
    std::optional<DiceRoll> current_roll{};
    std::array<std::optional<DiceRoll>, 2> opening_rolls{};
    std::optional<Side> winner{};
    int turn_number{1};

    bool has_piece(Side side, int step) const noexcept
    {
        if (step < 1 || step > 16)
            return false;
        return (board[side_index(side)] & (1u << step)) != 0;
    }

    void set_piece(Side side, int step, bool present) noexcept
    {
        if (step < 1 || step > 16)
            return;
        const std::uint32_t mask = 1u << step;
        if (present)
            board[side_index(side)] |= mask;
        else
            board[side_index(side)] &= ~mask;
    }

    int on_board_count(Side side) const noexcept;
    std::optional<Side> occupant_at(int column, int row,
                                    const Ruleset &rules = finkel_rules()) const noexcept;
    std::uint64_t state_hash() const noexcept;

    bool operator==(const Position &) const = default;
};

enum class EventKind : std::uint8_t {
    OpeningRolled,
    OpeningTied,
    OpeningDecided,
    DiceRolled,
    TurnPassed,
    PieceMoved,
    PieceCaptured,
    BonusRoll,
    PieceFinished,
    MatchWon,
};

struct TurnEvent {
    EventKind kind{EventKind::DiceRolled};
    Side side{Side::lower};
    DiceRoll roll{};
    int from{0};
    int to{0};
    Side captured_side{Side::upper};
    int captured_step{0};

    bool operator==(const TurnEvent &) const = default;
};

struct StepResult {
    Position next{};
    std::vector<TurnEvent> events{};
    bool ok{false};
};

// Initial position starting with the opening roll-off (lower rolls first).
Position initial_position(Side first_roller = Side::lower,
                          const Ruleset &rules = finkel_rules()) noexcept;

// Position ready for `starter` to take the first turn (skips opening roll-off).
Position starting_position(Side starter,
                           const Ruleset &rules = finkel_rules()) noexcept;

std::vector<Move> legal_moves(const Position &pos,
                              const Ruleset &rules = finkel_rules());

BlockedReason check_move_origin(const Position &pos, int from_step,
                                const Ruleset &rules = finkel_rules()) noexcept;

StepResult apply_roll(const Position &pos, DiceRoll roll,
                      const Ruleset &rules = finkel_rules());

StepResult apply_move(const Position &pos, const Move &move,
                      const Ruleset &rules = finkel_rules());

// Convenience overload when selecting by origin step (0 = reserve, 1..14 = board).
StepResult apply_move_from(const Position &pos, int from_step,
                           const Ruleset &rules = finkel_rules());

// Map 1-based step (1..route_length) to board Square. Returns std::nullopt for reserve or exit.
std::optional<Square> step_to_square(Side side, int step,
                                     const Ruleset &rules = finkel_rules()) noexcept;

// Map board (column, row) to 1-based step for the given side, if on its route.
std::optional<int> square_to_step(Side side, int column, int row,
                                  const Ruleset &rules = finkel_rules()) noexcept;

} // namespace ur
